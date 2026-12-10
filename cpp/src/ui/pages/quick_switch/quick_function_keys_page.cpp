#include "ui/pages/quick_switch/quick_function_keys_page.h"
#include "config/config_types.h"
#include "features/quick_switch/quick_switch_keys.h"
#include "ui/common/page_widgets.h"
#include "ui/replica_row/scroll_passthrough_controls.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace PageWidgets;

namespace {
QDoubleSpinBox *makeSecondsInput(const QString &name, int minimumMs, int maximumMs, int stepMs)
{
    auto *input = new ReplicaRowUi::ScrollPassthroughDoubleSpinBox;
    input->setObjectName(name);
    input->setDecimals(1);
    input->setRange(minimumMs / 1000.0, maximumMs / 1000.0);
    input->setSingleStep(stepMs / 1000.0);
    input->setSuffix(QStringLiteral(" s"));
    return input;
}
} // namespace

QuickFunctionKeysPage::QuickFunctionKeysPage(QWidget *parent) : KeyCapturePage(parent)
{
    setObjectName(QStringLiteral("quickFunctionKeysPage"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);
    layout->addWidget(makeHeading(QStringLiteral("快捷功能键")));

    auto *panel = addCollapsibleSection(layout, QStringLiteral("自动切屏"),
                                        QStringLiteral("automaticSwitchToggle"),
                                        QStringLiteral("automaticSwitchPanel"), true);
    auto *section = new QVBoxLayout(panel);
    section->setContentsMargins(16, 14, 16, 14);
    section->setSpacing(12);
    activateSource_ = new QCheckBox(QStringLiteral("图色逻辑触发时切换到源窗口"), panel);
    activateSource_->setObjectName(QStringLiteral("activateSourceOnColorLogicTrigger"));
    activateSource_->setToolTip(QStringLiteral("关闭后仍执行图色反馈和状态切换，也可使用长按快捷键切换。"));
    section->addWidget(activateSource_);

    cooldown_ = makeSecondsInput(QStringLiteral("automaticActivationCooldown"),
                                 kAutomaticActivationCooldownMinimumMs,
                                 kAutomaticActivationCooldownMaximumMs,
                                 kAutomaticActivationCooldownStepMs);
    cooldown_->setToolTip(QStringLiteral("图色逻辑触发后，自动切换到源窗口的最短间隔"));
    mouseQuietPeriod_ = makeSecondsInput(QStringLiteral("automaticActivationMouseQuietPeriod"),
                                         kAutomaticActivationMouseQuietPeriodMinimumMs,
                                         kAutomaticActivationMouseQuietPeriodMaximumMs,
                                         kAutomaticActivationMouseQuietPeriodStepMs);
    mouseQuietPeriod_->setToolTip(QStringLiteral(
        "按住鼠标或键盘按键时暂停自动切换。松开后等待指定时长，再次操作会重新计时。"));
    auto *timing = new QFormLayout;
    timing->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    timing->addRow(QStringLiteral("自动切换冷却"), cooldown_);
    timing->addRow(QStringLiteral("操作后暂停切换"), mouseQuietPeriod_);
    section->addLayout(timing);
    connect(activateSource_, &QCheckBox::toggled, cooldown_, &QWidget::setEnabled);
    connect(activateSource_, &QCheckBox::toggled, mouseQuietPeriod_, &QWidget::setEnabled);
    connect(activateSource_, &QCheckBox::toggled, this, &QuickFunctionKeysPage::activateSourceChanged);
    connect(cooldown_, &QDoubleSpinBox::valueChanged, this,
            [this](double seconds) { emit cooldownChanged(qRound(seconds * 1000.0)); });
    connect(mouseQuietPeriod_, &QDoubleSpinBox::valueChanged, this,
            [this](double seconds) { emit mouseQuietPeriodChanged(qRound(seconds * 1000.0)); });

    auto *group = new QGroupBox(QStringLiteral("长按切换到图色触发账号"), panel);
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

    section->addWidget(group);
    layout->addStretch(1);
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

void QuickFunctionKeysPage::setConfig(const AppConfig &config)
{
    const QSignalBlocker blocker(this);
    activateSource_->setChecked(config.activateSourceOnColorLogicTrigger);
    cooldown_->setEnabled(activateSource_->isChecked());
    mouseQuietPeriod_->setEnabled(activateSource_->isChecked());
    cooldown_->setValue(config.automaticActivationCooldownMs / 1000.0);
    mouseQuietPeriod_->setValue(config.automaticActivationMouseQuietPeriodMs / 1000.0);
    setTriggerSwitchKey(config.quickSwitch.triggerSwitchKey);
    triggerRecentSeconds_->setValue(config.quickSwitch.triggerSwitchRecentSeconds);
}
