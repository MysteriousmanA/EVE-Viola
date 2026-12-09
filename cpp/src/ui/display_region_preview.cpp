#include "ui/display_region_preview.h"

#include <cmath>
#include <utility>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "features/replica/statistics_coordinator.h"
#include "platform/window_capture_source.h"
#include "ui/display_region_selection.h"

class DisplayRegionCanvas final : public QWidget {
public:
    DisplayRegionCanvas(QLabel* status, const RegionPreset& preset)
        : status_(status), monitor_(preset.region),
          display_(expandedDisplayRegion(preset.region, preset.displayMargins, {}))
    {
        setObjectName(QStringLiteral("displayRegionCanvas"));
        setMinimumSize(320, 200);
        setMouseTracking(true);
        setCursor(Qt::OpenHandCursor);
    }

    void clearFrame()
    {
        if (!frame_.isNull()) {
            const QRect outer = displayRegion();
            monitor_ = monitorRegion();
            display_ = outer;
            previousSize_ = frame_.size();
        }
        frame_ = {};
        selection_ = {};
        panning_ = false;
        setCursor(Qt::OpenHandCursor);
        update();
    }

    bool setFrame(const QImage& frame, bool editInner)
    {
        const QRect visible = monitor_.intersected(frame.rect());
        if (visible.isEmpty()) { return false; }
        frame_ = frame;
        selection_ = DisplayRegionSelection(frame.size(), visible, display_.intersected(frame.rect()));
        selection_.editMonitor(editInner);
        if (previousSize_ == frame.size()) { refresh(); }
        else { fitDisplay(); }
        return true;
    }

    QSize sourceFrameSize() const { return frame_.size(); }
    QRect monitorRegion() const { return restoreEdges(selection_.monitor(), monitor_); }
    QRect displayRegion() const { return restoreEdges(selection_.display(), display_).united(monitorRegion()); }

    void editMonitor(bool enabled)
    {
        selection_.editMonitor(enabled);
        panning_ = false;
        update();
    }

    void fitDisplay()
    {
        if (frame_.isNull()) { return; }
        const QRectF box(selection_.display());
        scale_ = qMin(32.0, qMin(width() * 0.68 / box.width(), height() * 0.68 / box.height()));
        origin_ = QPointF(width(), height()) / 2 - box.center() * scale_;
        refresh();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(19, 23, 29));
        if (frame_.isNull()) { return; }
        painter.drawImage(view(), frame_, frame_.rect());
        painter.setRenderHint(QPainter::Antialiasing);
        selection_.paint(painter, view());
    }

    void resizeEvent(QResizeEvent* event) override
    {
        if (frame_.isNull()) { return; }
        const QSize delta = event->size() - event->oldSize();
        origin_ += QPointF(delta.width(), delta.height()) / 2;
    }

    void wheelEvent(QWheelEvent* event) override
    {
        if (frame_.isNull() || panning_ || selection_.dragging()) { return; }
        const auto delta = event->angleDelta().y() != 0
            ? event->angleDelta().y() : event->pixelDelta().y();
        const qreal fit = qMin(width() / qreal(frame_.width()), height() / qreal(frame_.height()));
        const qreal next = qBound(qMin(1.0, fit * 0.5), scale_ * std::pow(1.25, delta / 120.0), 64.0);
        const QPointF anchor = event->position();
        origin_ = anchor - (anchor - origin_) * (next / scale_);
        scale_ = next;
        refresh();
        event->accept();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (frame_.isNull() || event->button() != Qt::LeftButton) { return; }
        if (!selection_.press(view(), event->position())) {
            panning_ = true;
            panOffset_ = event->position() - origin_;
            setCursor(Qt::ClosedHandCursor);
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (frame_.isNull()) { return; }
        if (selection_.dragging()) {
            selection_.drag(view(), event->position());
            refresh();
        } else if (panning_) {
            origin_ = event->position() - panOffset_;
            update();
        } else {
            setCursor(selection_.cursor(view(), event->position(), Qt::OpenHandCursor));
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton || frame_.isNull()) { return; }
        mouseMoveEvent(event);
        selection_.release();
        panning_ = false;
        setCursor(selection_.cursor(view(), event->position(), Qt::OpenHandCursor));
    }

private:
    // Only the visible portions are editable. Keep hidden edges across account switches and saves.
    QRect restoreEdges(QRect edited, const QRect& original) const
    {
        if (frame_.isNull()) { return original; }
        const QRect visible = original.intersected(frame_.rect());
        if (edited.left() == visible.left()) { edited.setLeft(original.left()); }
        if (edited.top() == visible.top()) { edited.setTop(original.top()); }
        if (edited.right() == visible.right()) { edited.setRight(original.right()); }
        if (edited.bottom() == visible.bottom()) { edited.setBottom(original.bottom()); }
        return edited;
    }

    QRectF view() const { return {origin_, QSizeF(frame_.size()) * scale_}; }

    void refresh()
    {
        const auto display = selection_.display();
        const auto monitor = selection_.monitor();
        status_->setText(QStringLiteral("监控 %1 × %2    显示 %3 × %4    缩放 %5%")
            .arg(monitor.width()).arg(monitor.height())
            .arg(display.width()).arg(display.height()).arg(qRound(scale_ * 100)));
        update();
    }

    QLabel* status_;
    QRect monitor_;
    QRect display_;
    QSize previousSize_;
    QImage frame_;
    DisplayRegionSelection selection_;
    QPointF origin_;
    QPointF panOffset_;
    qreal scale_{1};
    bool panning_{};
};

DisplayRegionPreview::DisplayRegionPreview(StatisticsCoordinator& frames, const QList<WindowInfo>& sources,
                                         const RegionPreset& preset, QWidget* parent)
    : QDialog(parent), frames_(&frames)
{
    setObjectName(QStringLiteral("displayRegionPreview"));
    setWindowTitle(QStringLiteral("调整区域 · %1").arg(preset.name));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(680, 480);
    auto* layout = new QVBoxLayout(this);
    auto* modes = new QHBoxLayout;
    auto* display = new QRadioButton(QStringLiteral("显示区域（蓝色外框）"));
    auto* monitor = new QRadioButton(QStringLiteral("监控区域（橙色内框）"));
    display->setObjectName(QStringLiteral("editDisplayRegion"));
    monitor->setObjectName(QStringLiteral("editMonitorRegion"));
    display->setChecked(true);
    modes->addWidget(display);
    modes->addWidget(monitor);
    modes->addStretch();
    auto* accounts = new QComboBox;
    accounts->setObjectName(QStringLiteral("previewAccount"));
    accounts->setAccessibleName(QStringLiteral("选择账号示例"));
    accounts->setToolTip(QStringLiteral("切换参照画面，保留当前框选范围，不改变账号绑定。"));
    accounts->setMinimumWidth(150);
    accounts->setMaximumWidth(230);
    const auto preferred = selectWindowCaptureSource(sources);
    QHash<QString, int> counts;
    for (const auto& window : sources) {
        QString name = window.title.trimmed();
        if (name.startsWith(QStringLiteral("EVE - "), Qt::CaseInsensitive)) { name = name.mid(6).trimmed(); }
        if (name.isEmpty()) { name = QStringLiteral("EVE"); }
        const int occurrence = ++counts[name];
        if (occurrence > 1) { name += QStringLiteral("（%1）").arg(occurrence); }
        accounts->addItem(name, QVariant::fromValue<qulonglong>(window.hwnd));
        const int index = accounts->count() - 1;
        accounts->setItemData(index, window.title, Qt::ToolTipRole);
        if (window.hwnd == preferred) { accounts->setCurrentIndex(index); }
    }
    auto* accountLabel = new QLabel(accounts->accessibleName());
    accountLabel->setBuddy(accounts);
    modes->addWidget(accountLabel);
    modes->addWidget(accounts);
    layout->addLayout(modes);
    auto* hint = new QLabel(QStringLiteral("拖动所选框的边或角调整大小。编辑监控区域时，拖动框内可移动监控框，外框会按需扩大。滚轮缩放，拖动框外平移。"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* status = new QLabel;
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    canvas_ = new DisplayRegionCanvas(status, preset);
    connect(monitor, &QRadioButton::toggled, canvas_, &DisplayRegionCanvas::editMonitor);
    layout->addWidget(canvas_, 1);
    auto* actions = new QHBoxLayout;
    layout->addLayout(actions);
    actions->addWidget(status, 1);
    auto* fit = new QPushButton(QStringLiteral("居中适配"));
    fit->setAutoDefault(false);
    actions->addWidget(fit);
    connect(fit, &QPushButton::clicked, canvas_, &DisplayRegionCanvas::fitDisplay);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto* confirm = buttons->button(QDialogButtonBox::Ok);
    confirm->setText(QStringLiteral("确定"));
    confirm->setDefault(true);
    auto* cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setText(QStringLiteral("取消"));
    // While the frame loads, Cancel is the only enabled button. Keep Enter for confirmation.
    cancel->setAutoDefault(false);
    actions->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    const auto enableEditing = [display, monitor, fit, confirm](bool enabled) {
        display->setEnabled(enabled);
        monitor->setEnabled(enabled);
        fit->setEnabled(enabled);
        confirm->setEnabled(enabled);
    };
    connect(&frames, &StatisticsCoordinator::frameReady, this,
        [this, status, confirm, monitor, enableEditing](ReplicaId id, quint64 token, const QImage& frame) {
            if (id != StatisticsCoordinator::previewRecipient || token != request_) { return; }
            request_ = 0;
            if (!canvas_->setFrame(frame, monitor->isChecked())) {
                status->setText(QStringLiteral("监测区域完全位于该账号画面外，请切换账号或调整游戏窗口尺寸。"));
                return;
            }
            enableEditing(true);
            confirm->setDefault(true);
            confirm->setFocus(Qt::OtherFocusReason);
        });
    connect(&frames, &StatisticsCoordinator::frameUnavailable, this,
        [this, status](ReplicaId id, quint64 token, const QString& error) {
            if (id != StatisticsCoordinator::previewRecipient || token != request_) { return; }
            request_ = 0;
            status->setText(error.isEmpty() ? QStringLiteral("无法获取该账号画面，请切换账号或重新打开。")
                                            : QStringLiteral("无法获取该账号画面：%1").arg(error));
            status->setToolTip(error);
        });

    const auto loadAccount = [this, accounts, status, enableEditing] {
        cancelRequest();
        canvas_->clearFrame();
        enableEditing(false);
        status->setToolTip({});
        source_ = static_cast<std::uintptr_t>(accounts->currentData().toULongLong());
        request_ = frames_ ? frames_->requestPreviewFrame(source_) : 0;
        status->setText(request_ ? QStringLiteral("正在获取该账号的定格画面…")
                                 : QStringLiteral("无法提交预览请求，请检查截图服务或已打开的预览窗口。"));
    };
    connect(accounts, &QComboBox::currentIndexChanged, this, loadAccount);
    connect(this, &QDialog::finished, this, &DisplayRegionPreview::cancelRequest);
    loadAccount();
}

DisplayRegionPreview::~DisplayRegionPreview()
{
    cancelRequest();
}

void DisplayRegionPreview::cancelRequest()
{
    const auto token = std::exchange(request_, 0);
    if (frames_ && token) { frames_->cancelPreviewFrame(token); }
}

QSize DisplayRegionPreview::sourceFrameSize() const
{
    return canvas_->sourceFrameSize();
}

QRect DisplayRegionPreview::displayRegion() const
{
    return canvas_->displayRegion();
}

QRect DisplayRegionPreview::monitorRegion() const
{
    return canvas_->monitorRegion();
}
