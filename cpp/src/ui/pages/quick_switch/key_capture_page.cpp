#include "ui/pages/quick_switch/key_capture_page.h"
#include "features/quick_switch/quick_switch_keys.h"

#include <array>

#include <QApplication>
#include <QEvent>
#include <QPushButton>
#include <QSignalBlocker>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

QString KeyCapturePage::keyLabel(const QString &key)
{
    const auto input = quickSwitchKeyboardInput(key);
    if (!input.has_value()) {
        return key;
    }

#ifdef Q_OS_WIN
    const UINT scanCode = MapVirtualKeyW(static_cast<UINT>(input->virtualKey), MAPVK_VK_TO_VSC);
    if (scanCode != 0) {
        LONG keyNameParameter = static_cast<LONG>((scanCode & 0xFF) << 16);
        if (input->extended) {
            keyNameParameter |= 1L << 24;
        }
        std::array<wchar_t, 128> buffer{};
        const int length =
            GetKeyNameTextW(keyNameParameter, buffer.data(), static_cast<int>(buffer.size()));
        if (length > 0) {
            return QString::fromWCharArray(buffer.data(), length);
        }
    }
#endif

    return QStringLiteral("VK 0x%1").arg(input->virtualKey, 2, 16, QLatin1Char('0')).toUpper();
}

KeyCapturePage::~KeyCapturePage()
{
    finishListening();
}

QPushButton *KeyCapturePage::makeListenButton(const QString &name, const QString &toolTip)
{
    auto *button = new QPushButton(QStringLiteral("监听以选择"), this);
    button->setObjectName(name);
    button->setCheckable(true);
    button->setToolTip(toolTip);
    connect(button, &QPushButton::clicked, this, [this, button](bool checked) {
        finishListening();
        if (checked) {
            activeListenButton_ = button;
            button->setText(QStringLiteral("正在监听…（点击取消）"));
            qApp->installEventFilter(this);
            emit captureRequested(true);
        }
    });
    return button;
}

void KeyCapturePage::finishListening()
{
    if (!activeListenButton_) {
        return;
    }
    auto *button = activeListenButton_;
    activeListenButton_ = nullptr;
    button->setText(QStringLiteral("监听以选择"));
    const QSignalBlocker blocker(button);
    button->setChecked(false);
    qApp->removeEventFilter(this);
    emit captureRequested(false);
}

bool KeyCapturePage::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ApplicationDeactivate ||
        (watched == window() && event->type() == QEvent::WindowDeactivate) ||
        ((watched == this || watched == activeListenButton_) && event->type() == QEvent::Hide)) {
        finishListening();
    }
    return QWidget::eventFilter(watched, event);
}

void KeyCapturePage::captureInput(const QString &key)
{
    if (!activeListenButton_) {
        return;
    }
    const QString normalized = normalizeQuickSwitchKey(key);
    if (normalized.isEmpty()) {
        activeListenButton_->setText(QStringLiteral("无法识别，继续监听…"));
    } else if (applyCapturedKey(activeListenButton_, normalized)) {
        finishListening();
        return;
    }
    emit captureRequested(true);
}
