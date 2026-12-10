#include "ui/pages/quick_switch/quick_function_keys_page.h"
#include "config/config_types.h"
#include "features/quick_switch/quick_switch_keys.h"
#include "ui/common/page_widgets.h"
#include "ui/replica_row/scroll_passthrough_controls.h"

#include <algorithm>
#include <utility>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QVariant>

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
    buildLogicShortcuts(layout);
    layout->addStretch(1);
}

void QuickFunctionKeysPage::buildLogicShortcuts(QVBoxLayout *layout)
{
    auto *panel = addCollapsibleSection(layout, QStringLiteral("图色逻辑控制快捷键"),
                                        QStringLiteral("logicShortcutsToggle"),
                                        QStringLiteral("logicShortcutsPanel"));
    auto *section = new QVBoxLayout(panel);
    section->setContentsMargins(16, 14, 16, 14);
    section->setSpacing(12);
    section->addWidget(makeDescription(QStringLiteral(
        "快捷键只控制前台 EVE 账号。例如，勾选 Shift，监听主键 R，再选择“预警 → 反预警”。"
        "只有预警正在运行时，按 Shift+R 才会切换，重复按不会切回。\n"
        "选择“无 → 反预警”可开始反预警，选择“预警 → 无”可结束预警。"
        "目标尚未绑定时，会在“逻辑列表”中为该账号添加并启用。\n"
        "游戏仍会收到按键。请避免将修饰键本身设为切号键。")));

    auto *form = new QFormLayout;
    auto *checks = new QHBoxLayout;
    modifiers_ = new QButtonGroup(this);
    modifiers_->setExclusive(false);
    const auto addModifier = [&](const QString &name, Qt::KeyboardModifier modifier) {
        auto *check = new QCheckBox(name, panel);
        check->setObjectName(QStringLiteral("logicShortcut") + name);
        modifiers_->addButton(check, modifier);
        checks->addWidget(check);
    };
    addModifier(QStringLiteral("Ctrl"), Qt::ControlModifier);
    addModifier(QStringLiteral("Alt"), Qt::AltModifier);
    addModifier(QStringLiteral("Shift"), Qt::ShiftModifier);
    addModifier(QStringLiteral("Win"), Qt::MetaModifier);
    checks->addStretch();
    form->addRow(QStringLiteral("修饰键（可多选或留空）"), checks);

    auto *keyRow = new QHBoxLayout;
    logicKeyLabel_ = new QLabel(panel);
    logicKeyLabel_->setObjectName(QStringLiteral("logicShortcutKeyValue"));
    listenLogicKey_ = makeListenButton(QStringLiteral("listenLogicShortcutKey"),
        QStringLiteral("只需按下主键。请在上方勾选需要的修饰键。再次点击可取消监听。"));
    keyRow->addWidget(logicKeyLabel_);
    keyRow->addWidget(listenLogicKey_);
    keyRow->addStretch();
    form->addRow(QStringLiteral("主键"), keyRow);

    const auto makeRuleChoice = [&](const QString &name) {
        auto *choice = new ReplicaRowUi::ScrollPassthroughCombo(panel);
        choice->setObjectName(name);
        choice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        choice->setPlaceholderText(QStringLiteral("请选择逻辑"));
        connect(choice, &QComboBox::currentIndexChanged, this, &QuickFunctionKeysPage::updateShortcutEditor);
        return choice;
    };
    auto *fromRow = new QHBoxLayout;
    fromRule_ = makeRuleChoice(QStringLiteral("logicShortcutFromRule"));
    requireTriggered_ = new QCheckBox(QStringLiteral("需要触发状态"), panel);
    requireTriggered_->setObjectName(QStringLiteral("logicShortcutRequireTriggered"));
    requireTriggered_->setToolTip(QStringLiteral(
        "勾选后，仅当前台账号的起始逻辑已触发且条件仍成立时，按键才会切换或停止。"));
    fromRow->addWidget(fromRule_, 1);
    fromRow->addWidget(requireTriggered_);
    auto *fromLabel = new QLabel(QStringLiteral("起始逻辑"), panel);
    fromLabel->setBuddy(fromRule_);
    form->addRow(fromLabel, fromRow);
    toRule_ = makeRuleChoice(QStringLiteral("logicShortcutToRule"));
    form->addRow(QStringLiteral("切换至"), toRule_);
    section->addLayout(form);

    auto *actionsRow = new QWidget(panel);
    auto *actions = new QHBoxLayout(actionsRow);
    actions->setContentsMargins(0, 0, 0, 0);
    addShortcut_ = new QPushButton(QStringLiteral("添加快捷键"), actionsRow);
    addShortcut_->setObjectName(QStringLiteral("addLogicShortcut"));
    shortcutHint_ = makeDescription({});
    shortcutHint_->setObjectName(QStringLiteral("logicShortcutHint"));
    actions->addWidget(addShortcut_);
    actions->addWidget(shortcutHint_, 1);
    section->addWidget(actionsRow);

    shortcutList_ = new QListWidget(panel);
    shortcutList_->setObjectName(QStringLiteral("logicShortcutList"));
    shortcutList_->setAccessibleName(QStringLiteral("已绑定的图色逻辑控制快捷键"));
    section->addWidget(shortcutList_);
    removeShortcut_ = new QPushButton(QStringLiteral("删除所选快捷键"), panel);
    removeShortcut_->setObjectName(QStringLiteral("removeLogicShortcut"));
    section->addWidget(removeShortcut_, 0, Qt::AlignLeft);

    connect(modifiers_, &QButtonGroup::idToggled, this, &QuickFunctionKeysPage::updateShortcutEditor);
    connect(this, &KeyCapturePage::captureRequested, actionsRow, &QWidget::setDisabled);
    connect(shortcutList_, &QListWidget::itemSelectionChanged, this, [this] {
        removeShortcut_->setEnabled(!shortcutList_->selectedItems().isEmpty());
    });
    connect(addShortcut_, &QPushButton::clicked, this, [this] {
        shortcuts_.append(pendingShortcut());
        logicKey_.clear();
        refreshShortcutList();
        shortcutList_->setCurrentRow(shortcutList_->count() - 1);
        emit logicShortcutsChanged(shortcuts_);
    });
    connect(removeShortcut_, &QPushButton::clicked, this, [this] {
        const int row = shortcutList_->currentRow();
        if (row < 0) { return; }
        shortcuts_.removeAt(row);
        refreshShortcutList();
        emit logicShortcutsChanged(shortcuts_);
    });
    refreshShortcutList();
}

LogicShortcut QuickFunctionKeysPage::pendingShortcut() const
{
    int modifiers = 0;
    for (auto *button : modifiers_->buttons()) {
        if (button->isChecked()) { modifiers |= modifiers_->id(button); }
    }
    return {logicKey_, modifiers, fromRule_->currentData().toInt(), toRule_->currentData().toInt(),
            requireTriggered_->isChecked()};
}

void QuickFunctionKeysPage::updateShortcutEditor()
{
    const bool hasSource = fromRule_->currentData().toInt() > 0;
    requireTriggered_->setEnabled(hasSource);
    if (!hasSource) { requireTriggered_->setChecked(false); }
    const auto pending = pendingShortcut();
    logicKeyLabel_->setText(pending.key.isEmpty() ? QStringLiteral("未选择") : keyLabel(pending.key));
    const bool used = std::ranges::any_of(std::as_const(shortcuts_), [&pending](const LogicShortcut &shortcut) {
        return shortcut.key == pending.key && shortcut.modifiers == pending.modifiers;
    });
    QString hint;
    if (used) {
        hint = QStringLiteral("此快捷键已绑定。请先删除原绑定或更换按键。");
    } else if (fromRule_->count() <= 1) {
        hint = QStringLiteral("请先在“图色逻辑”页创建逻辑。");
    } else if (fromRule_->currentIndex() < 0 || toRule_->currentIndex() < 0) {
        hint = QStringLiteral("请选择起始逻辑和目标逻辑。");
    } else if (pending.fromRule == pending.toRule) {
        hint = pending.fromRule == 0 ? QStringLiteral("起始逻辑和目标逻辑不能都为“无”。")
                                     : QStringLiteral("请选择不同的起始逻辑和目标逻辑。");
    }
    shortcutHint_->setText(hint);
    addShortcut_->setEnabled(!pending.key.isEmpty() && hint.isEmpty());
}

void QuickFunctionKeysPage::refreshShortcutList()
{
    const auto ruleLabel = [this](int number) {
        if (number == kLegacyAnyLogicRule) { return QStringLiteral("任意关联逻辑（旧设置）"); }
        const int index = fromRule_->findData(number);
        return index >= 0 ? fromRule_->itemText(index)
                          : QStringLiteral("#%1（逻辑不存在，快捷键已停用）").arg(number);
    };
    const int selected = shortcutList_->currentRow();
    shortcutList_->clear();
    for (const auto &shortcut : std::as_const(shortcuts_)) {
        QStringList keys;
        for (auto *button : modifiers_->buttons()) {
            if (shortcut.modifiers & modifiers_->id(button)) { keys.append(button->text()); }
        }
        keys.append(keyLabel(shortcut.key));
        auto source = ruleLabel(shortcut.fromRule);
        if (shortcut.requireTriggered) { source += QStringLiteral("（需要触发状态）"); }
        const auto text = keys.join(QLatin1Char('+')) + QStringLiteral("    ")
            + source + QStringLiteral("  →  ") + ruleLabel(shortcut.toRule);
        auto *entry = new QListWidgetItem(text, shortcutList_);
        entry->setToolTip(text);
    }
    shortcutList_->setCurrentRow(qMin(selected, shortcutList_->count() - 1));
    shortcutList_->setVisible(!shortcuts_.isEmpty());
    removeShortcut_->setVisible(!shortcuts_.isEmpty());
    removeShortcut_->setEnabled(shortcutList_->currentRow() >= 0);
    updateShortcutEditor();
}

void QuickFunctionKeysPage::setLogicRules(const AppConfig &config)
{
    for (auto *choice : {fromRule_, toRule_}) {
        const QSignalBlocker blocker(choice);
        const QVariant selected = choice->count() ? choice->currentData() : QVariant(0);
        choice->clear();
        choice->addItem(QStringLiteral("无"), 0);
        for (const auto &rule : config.colorRules) {
            if (rule.number <= 0) { continue; }
            choice->addItem(QStringLiteral("#%1 %2").arg(rule.number).arg(rule.note).trimmed(), rule.number);
        }
        // A removed selection must not silently become a start or stop command.
        choice->setCurrentIndex(choice->findData(selected));
    }
    shortcuts_ = normalizeLogicShortcuts(config.quickSwitch.logicShortcuts);
    refreshShortcutList();
}

bool QuickFunctionKeysPage::applyCapturedKey(QPushButton *button, const QString &key)
{
    if (button == listenLogicKey_) {
        if (!isLogicShortcutKey(key)) {
            button->setText(QStringLiteral("请按非修饰键，继续监听…"));
            return false;
        }
        logicKey_ = key;
        updateShortcutEditor();
        return true;
    }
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
    setLogicRules(config);
}
