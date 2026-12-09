#include "ui/pages/quick_switch/quick_function_keys_page.h"
#include "features/quick_switch/quick_switch_keys.h"
#include "ui/common/page_widgets.h"
#include "ui/replica_row/scroll_passthrough_controls.h"

#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace PageWidgets;

QuickFunctionKeysPage::QuickFunctionKeysPage(QWidget *parent) : KeyCapturePage(parent)
{
    setObjectName(QStringLiteral("quickFunctionKeysPage"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);
    layout->addWidget(makeHeading(QStringLiteral("快捷功能键")));

    auto *group = new QGroupBox(QStringLiteral("长按切换到图色触发账号"), this);
    auto *settings = new QGridLayout(group);
    settings->addWidget(makeDescription(QStringLiteral(
        "默认使用空格键，短按保留原操作。长按 300 毫秒后，按账号名在全部账号中循环查找最近 10 秒内"
        "触发图色逻辑的窗口，不受循环组限制。跳过当前窗口和排除时长内查看过的账号。"
        "没有符合条件的窗口时，可继续按住等待新触发。每次长按最多切换一次。")), 0, 0, 1, 4);

    triggerKeyLabel_ = new QLabel(group);
    triggerKeyLabel_->setObjectName(QStringLiteral("triggerSwitchKeyValue"));
    settings->addWidget(new QLabel(QStringLiteral("长按快捷键"), group), 1, 0);
    settings->addWidget(triggerKeyLabel_, 1, 1);
    settings->addWidget(makeListenButton(
        QStringLiteral("listenTriggerSwitchKey"),
        QStringLiteral("监听单个键盘键，再次点击可取消。不支持鼠标侧键。")), 1, 2);

    auto *recentLabel = new QLabel(QStringLiteral("已查看账号的排除时长"), group);
    triggerRecentSeconds_ = new ReplicaRowUi::ScrollPassthroughSpinBox(group);
    triggerRecentSeconds_->setObjectName(QStringLiteral("triggerSwitchRecentSeconds"));
    triggerRecentSeconds_->setRange(1, 3600);
    triggerRecentSeconds_->setValue(10);
    triggerRecentSeconds_->setSuffix(QStringLiteral(" 秒"));
    recentLabel->setBuddy(triggerRecentSeconds_);
    settings->addWidget(recentLabel, 2, 0);
    settings->addWidget(triggerRecentSeconds_, 2, 1, 1, 2, Qt::AlignLeft);
    settings->setColumnStretch(3, 1);
    connect(triggerRecentSeconds_, &QSpinBox::valueChanged,
            this, &QuickFunctionKeysPage::triggerSwitchRecentSecondsChanged);

    layout->addWidget(group);
    layout->addStretch(1);
    setTriggerSwitchKey(kDefaultTriggerSwitchKey);
}

bool QuickFunctionKeysPage::applyCapturedKey(QPushButton *button, const QString &key)
{
    if (!quickSwitchKeyboardInput(key).has_value()) {
        button->setText(QStringLiteral("请按键盘键，继续监听…"));
        return false;
    }
    setTriggerSwitchKey(key);
    emit triggerSwitchKeyChanged(key);
    return true;
}

void QuickFunctionKeysPage::setTriggerSwitchKey(const QString &key)
{
    const QString normalized = normalizeQuickSwitchKey(key);
    const auto &binding =
        quickSwitchKeyboardInput(normalized).has_value() ? normalized : kDefaultTriggerSwitchKey;
    triggerKeyLabel_->setText(binding == kDefaultTriggerSwitchKey ? QStringLiteral("空格") : keyLabel(binding));
}

void QuickFunctionKeysPage::setTriggerSwitchRecentSeconds(int seconds)
{
    const QSignalBlocker blocker(triggerRecentSeconds_);
    triggerRecentSeconds_->setValue(qBound(1, seconds, 3600));
}
