#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"

#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>
#ifdef Q_OS_WIN
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QToolButton>
#include <qt_windows.h>
#endif
#include "ui/expedition_timing_page.h"
#include "ui/pages/quick_switch/quick_function_keys_page.h"
#include "ui/pages/quick_switch/quick_switch_page.h"
#include "ui/theme.h"

namespace {

class FormInputWheelFilter final : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Wheel
            && (qobject_cast<QComboBox*>(watched) || qobject_cast<QSpinBox*>(watched)
                || qobject_cast<QDoubleSpinBox*>(watched))) {
            // Let the scrollable parent handle wheel input over the control.
            event->ignore();
            return true;
        }
        return false;
    }
};

#ifdef Q_OS_WIN
class WindowPinButton final : public QToolButton {
public:
    explicit WindowPinButton(QWidget& owner)
        : QToolButton(&owner), owner_(owner)
    {
        // An owned tool window lets the pin share the caption without replacing the system buttons.
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus
                       | Qt::NoDropShadowWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_Hover);
        setAttribute(Qt::WA_Resized); // Preserve the native caption size on the first show.
        setObjectName(QStringLiteral("pinMainWindowButton"));
        setCheckable(true);
        updateLabel();

        connect(this, &QToolButton::clicked, this, [this](bool pinned) {
            const auto window = reinterpret_cast<HWND>(owner_.winId());
            SetWindowPos(window, pinned ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            // Keep the pin above the caption when the owner moves between Z-order groups.
            SetWindowPos(reinterpret_cast<HWND>(winId()), HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            setChecked((GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);
            updateLabel();
        });
        owner_.installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == &owner_) {
            switch (event->type()) {
            case QEvent::Show:
            case QEvent::WindowStateChange:
            case QEvent::DevicePixelRatioChange:
                QTimer::singleShot(0, this, [this] { positionInCaption(); });
                break;
            case QEvent::Move:
            case QEvent::Resize:
                if (isVisible()) {
                    positionInCaption();
                }
                break;
            case QEvent::Hide:
                hide();
                break;
            case QEvent::WindowActivate:
            case QEvent::WindowDeactivate:
                update();
                break;
            default:
                break;
            }
        }
        return QToolButton::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent*) override
    {
        const auto colors = QGuiApplication::palette();
        const bool active = owner_.isActiveWindow();
        QColor ink = colors.color(active ? QPalette::Active : QPalette::Inactive, QPalette::WindowText);
        if (!active && !isChecked() && !underMouse()) {
            ink.setAlpha(150);
        }
        QPainter painter(this);
        QColor background = ink;
        // Layered windows pass clicks through fully transparent pixels.
        background.setAlpha(isDown() ? 64 : underMouse() ? 40 : isChecked() ? 28 : 1);
        painter.fillRect(rect(), background);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(width() / 2.0, height() / 2.0);
        painter.setPen(QPen(ink, 1.15, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

        QPainterPath pin;
        pin.moveTo(-3, -6);
        pin.lineTo(3, -6);
        pin.lineTo(3, -4);
        pin.lineTo(2, -4);
        pin.lineTo(2, -1);
        pin.lineTo(4, 1);
        pin.lineTo(4, 2);
        pin.lineTo(-4, 2);
        pin.lineTo(-4, 1);
        pin.lineTo(-2, -1);
        pin.lineTo(-2, -4);
        pin.lineTo(-3, -4);
        pin.closeSubpath();
        if (isChecked()) {
            painter.fillPath(pin, ink);
        }
        painter.drawPath(pin);
        painter.drawLine(QPointF(0, 2), QPointF(0, 6));
    }

private:
    void updateLabel()
    {
        const auto label = isChecked() ? QStringLiteral("取消窗口置顶") : QStringLiteral("窗口置顶");
        setToolTip(label);
        setAccessibleName(label);
    }

    void positionInCaption(int retries = 6)
    {
        if (!owner_.isVisible() || owner_.isMinimized() || owner_.isFullScreen()) {
            hide();
            return;
        }

        const auto window = reinterpret_cast<HWND>(owner_.winId());
        TITLEBARINFOEX titleBar{};
        titleBar.cbSize = sizeof(titleBar);
        SendMessageW(window, WM_GETTITLEBARINFOEX, 0, reinterpret_cast<LPARAM>(&titleBar));
        // TITLEBARINFOEX reports the minimize button at index 2 in physical screen coordinates.
        const auto& minimize = titleBar.rgrect[2];
        if (IsRectEmpty(&minimize)) {
            hide();
            // The system can finish laying out the caption after the first show event.
            if (retries > 0) {
                QTimer::singleShot(50, this, [this, retries] { positionInCaption(retries - 1); });
            }
            return;
        }

        const auto button = reinterpret_cast<HWND>(winId());
        const int width = minimize.right - minimize.left;
        const int height = minimize.bottom - minimize.top;
        SetWindowPos(button, nullptr, minimize.left - width, minimize.top, width, height,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        show();
    }

    QWidget& owner_;
};
#endif

QWidget* makeScrollablePage(QWidget* page, const QString& objectName)
{
    auto* scrollArea = new QScrollArea;
    scrollArea->setObjectName(objectName);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidgetResizable(true);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setWidget(page);
    return scrollArea;
}

} // namespace

void MainWindow::buildWindowLayout()
{
    qApp->installEventFilter(new FormInputWheelFilter(this));
    setWindowTitle(QStringLiteral("EVE-Viola"));
    resize(980, 680);
    setMinimumSize(720, 480);
    applyAppTheme(services_.config.theme);

#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        new WindowPinButton(*this);
    }
#endif

    auto* root = new QWidget;
    root->setObjectName(QStringLiteral("managerRoot"));
    setCentralWidget(root);
    auto* outer = new QVBoxLayout(root);
    outer->setContentsMargins(16, 12, 16, 12);
    outer->setSpacing(10);

    mainTabs_ = new QTabWidget;
    auto* tabs = mainTabs_;
    tabs->setObjectName(QStringLiteral("mainTabs"));
    tabs->tabBar()->setExpanding(false);
    tabs->addTab(buildHomePage(), QStringLiteral("首页"));
    tabs->addTab(buildReplicaListPage(), QStringLiteral("小窗列表"));
    tabs->addTab(buildRegionPresetPage(), QStringLiteral("区域预设"));
    tabs->addTab(services_.colorLogic.buildRulePage(this), QStringLiteral("图色逻辑"));
    tabs->addTab(services_.colorLogic.buildLogicListPage(), QStringLiteral("逻辑列表"));
    auto* switching = new QuickSwitchPage;
    auto* functions = new QuickFunctionKeysPage;
    connectQuickSwitchPages(*switching, *functions);
    tabs->addTab(
        makeScrollablePage(switching, QStringLiteral("quickSwitchPageScroll")),
        QStringLiteral("多开管理"));
    tabs->addTab(
        makeScrollablePage(functions, QStringLiteral("quickFunctionKeysPageScroll")),
        QStringLiteral("快捷功能键"));
    tabs->addTab(buildPagePartitionPage(), QStringLiteral("页面分区"));
    auto* expeditionTimingPage = static_cast<ExpeditionTimingPage*>(
        buildExpeditionTimingPage());
    const int expeditionTimingTab = tabs->addTab(
        makeScrollablePage(
            expeditionTimingPage, QStringLiteral("expeditionTimingPageScroll")),
        QStringLiteral("远征计时"));
    connect(
        tabs->tabBar(), &QTabBar::tabBarClicked,
        expeditionTimingPage,
        [expeditionTimingPage, expeditionTimingTab](int clickedTab) {
            if (clickedTab == expeditionTimingTab) {
                expeditionTimingPage->syncCurrentTime();
            }
        });
    tabs->addTab(buildDesktopPetPage(), QStringLiteral("摸鱼桌宠"));
    outer->addWidget(tabs);

    auto* bottomBar = new QWidget;
    bottomBar->setObjectName(QStringLiteral("bottomBar"));
    auto* bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(8);
    auto* forceQuitButton = new QPushButton(QStringLiteral("强制退出"));
    forceQuitButton->setObjectName(QStringLiteral("forceQuitButton"));
    forceQuitButton->setCursor(Qt::PointingHandCursor);
    // Mouse activation must not trigger a focused editor's save-on-blur handler.
    forceQuitButton->setFocusPolicy(Qt::TabFocus);
    forceQuitButton->setToolTip(QStringLiteral("按下即结束本程序和所有小窗，不保存配置，不等待后台任务。"));
    connect(forceQuitButton, &QPushButton::pressed, this, &ApplicationShutdown::forceQuit);
    bottomLayout->addWidget(forceQuitButton);
    bottomLayout->addStretch(1);
    outer->addWidget(bottomBar, 0);
}

QWidget* MainWindow::buildExpeditionTimingPage()
{
    return new ExpeditionTimingPage;
}
