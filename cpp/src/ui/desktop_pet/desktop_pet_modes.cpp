#include "ui/desktop_pet_page.h"

#include <algorithm>
#include <utility>

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QUuid>
#include <QVBoxLayout>

#include "features/desktop_pet/astrbot_notifier.h"
#include "ui/desktop_pet/desktop_pet_mode_icon.h"
#include "ui/desktop_pet/floating_pet_window.h"

namespace {

QColor nextModeColor(const QList<DesktopPetMode>& modes)
{
    // Choose a hue in the largest gap between the existing mode colors.
    QList<int> hues;
    for (const auto& mode : modes) {
        if (mode.color.hue() >= 0) { hues.append(mode.color.hue()); }
    }
    if (hues.isEmpty()) { return DesktopPetMode::Resident.color; }
    std::sort(hues.begin(), hues.end());
    int start = hues.last();
    int gap = hues.first() + 360 - start;
    for (int i = 1; i < hues.size(); ++i) {
        if (hues[i] - hues[i - 1] > gap) {
            start = hues[i - 1];
            gap = hues[i] - start;
        }
    }
    return QColor::fromRgb(QColor::fromHsv((start + gap / 2) % 360, 170, 235).rgb());
}

} // namespace

void DesktopPetPage::buildModeSettings(QWidget* panel)
{
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(10);
    auto* actions = new QHBoxLayout;
    auto* add = new QPushButton(QStringLiteral("新建模式"), panel);
    add->setObjectName(QStringLiteral("desktopPetAddMode"));
    deleteModeButton_ = new QPushButton(QStringLiteral("删除模式"), panel);
    deleteModeButton_->setObjectName(QStringLiteral("desktopPetDeleteMode"));
    actions->addWidget(add);
    actions->addWidget(deleteModeButton_);
    actions->addStretch(1);
    layout->addLayout(actions);

    auto* form = new QFormLayout;
    auto* identity = new QHBoxLayout;
    modeName_ = new QLineEdit(panel);
    modeName_->setObjectName(QStringLiteral("desktopPetModeName"));
    modeColor_ = new QPushButton(panel);
    modeColor_->setObjectName(QStringLiteral("desktopPetModeColor"));
    modeColor_->setToolTip(QStringLiteral("选择桌宠头像外圈和模式菜单的颜色"));
    identity->addWidget(modeName_, 1);
    identity->addWidget(modeColor_);
    form->addRow(QStringLiteral("模式名称"), identity);
    layout->addLayout(form);

    showReplicas_ = new QCheckBox(QStringLiteral("展示小窗"), panel);
    showReplicas_->setObjectName(QStringLiteral("desktopPetShowReplicas"));
    showReplicas_->setToolTip(QStringLiteral("按原有设置显示小窗和划线，关闭时暂时隐藏"));
    monitorLogic_ = new QCheckBox(QStringLiteral("图色逻辑监控"), panel);
    monitorLogic_->setObjectName(QStringLiteral("desktopPetMonitorLogic"));
    monitorLogic_->setToolTip(QStringLiteral("关闭后停止检测并取消勾选 AstrBot 通知。重新开启监控后可手动启用通知。"));
    layout->addWidget(showReplicas_);
    layout->addWidget(monitorLogic_);

    auto* options = new QVBoxLayout;
    options->setContentsMargins(24, 0, 0, 0);
    triggerLogic_ = new QCheckBox(QStringLiteral("触发图色逻辑"), panel);
    triggerLogic_->setObjectName(QStringLiteral("desktopPetTriggerLogic"));
    triggerLogic_->setToolTip(QStringLiteral("执行规则动作和槽位跳转。关闭后仍可检测条件并发送提醒。"));
    allowJump_ = new QCheckBox(QStringLiteral("允许自动切换游戏窗口"), panel);
    allowJump_->setObjectName(QStringLiteral("desktopPetAllowJump"));
    allowJump_->setToolTip(QStringLiteral("还需开启“快捷功能键”→“自动切屏”中的“图色逻辑触发时切换到源窗口”。此选项不影响手动切窗和规则槽位跳转。"));
    notifyAstrBot_ = new QCheckBox(QStringLiteral("发送 AstrBot 通知"), panel);
    notifyAstrBot_->setObjectName(QStringLiteral("desktopPetNotifyAstrBot"));
    options->addWidget(triggerLogic_);
    auto* activation = new QHBoxLayout;
    activation->setContentsMargins(24, 0, 0, 0);
    activation->addWidget(allowJump_);
    options->addLayout(activation);
    options->addWidget(notifyAstrBot_);
    layout->addLayout(options);
    modeDescription_ = new QLabel(panel);
    modeDescription_->setObjectName(QStringLiteral("desktopPetModeDescription"));
    modeDescription_->setWordWrap(true);
    layout->addWidget(modeDescription_);

    connect(modeCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0 && index < modes_.modes.size()) { setMode(modes_.modes.at(index)); }
    });
    connect(add, &QPushButton::clicked, this, &DesktopPetPage::addMode);
    connect(deleteModeButton_, &QPushButton::clicked, this, &DesktopPetPage::deleteMode);
    connect(modeName_, &QLineEdit::editingFinished, this, &DesktopPetPage::renameMode);
    connect(modeColor_, &QPushButton::clicked, this, [this] {
        const auto previous = mode();
        const QColor color = QColorDialog::getColor(previous.color, this, QStringLiteral("桌宠边框颜色"));
        if (!color.isValid() || color == previous.color) { return; }
        modes_.modes[modes_.activeIndex].color = QColor::fromRgb(color.rgb());
        applyModeChange(previous);
    });
    const auto updateOptions = [this] {
        const auto previous = mode();
        auto& current = modes_.modes[modes_.activeIndex];
        current.showReplicas = showReplicas_->isChecked();
        current.monitorLogic = monitorLogic_->isChecked();
        current.triggerLogic = triggerLogic_->isChecked();
        current.allowJump = allowJump_->isChecked();
        current.notifyAstrBot = current.monitorLogic && notifyAstrBot_->isChecked();
        applyModeChange(previous);
    };
    for (auto* box : {showReplicas_, monitorLogic_, triggerLogic_, allowJump_, notifyAstrBot_}) {
        connect(box, &QCheckBox::toggled, this, updateOptions);
    }
}

void DesktopPetPage::addMode()
{
    const auto previous = mode();
    DesktopPetMode created;
    created.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    created.name = QStringLiteral("新模式");
    for (int i = 2; modes_.nameInUse(created.name); ++i) {
        created.name = QStringLiteral("新模式 %1").arg(i);
    }
    created.color = nextModeColor(modes_.modes);
    modes_.modes.append(created);
    modes_.activeIndex = modes_.modes.size() - 1;
    applyModeChange(previous);
    modeName_->setFocus();
    modeName_->selectAll();
}

void DesktopPetPage::deleteMode()
{
    if (modes_.modes.size() <= 1) { return; }
    const auto previous = mode();
    const auto fallback = modes_.modes.at(modes_.activeIndex == 0 ? 1 : 0);
    if (QMessageBox::question(this, QStringLiteral("删除模式"),
            QStringLiteral("删除“%1”并切换到“%2”？").arg(previous.name, fallback.name),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) { return; }
    modes_.modes.removeAt(modes_.activeIndex);
    modes_.activeIndex = 0;
    applyModeChange(previous);
}

void DesktopPetPage::renameMode()
{
    const auto previous = mode();
    const QString name = modeName_->text().trimmed();
    if (name.isEmpty() || modes_.nameInUse(name, modes_.activeIndex)) {
        modeName_->setText(previous.name);
        modeDescription_->setText(QStringLiteral("模式名称不能为空或与其他模式重名，已保留原名称。"));
        return;
    }
    modeName_->setText(name);
    if (name == previous.name) { return; }
    modes_.modes[modes_.activeIndex].name = name;
    applyModeChange(previous);
}

void DesktopPetPage::setMode(DesktopPetMode selected)
{
    const int index = modes_.indexOf(selected.id);
    if (index < 0 || index == modes_.activeIndex) { return; }
    const auto previous = mode();
    modes_.activeIndex = index;
    applyModeChange(previous);
}

void DesktopPetPage::applyModeChange(const DesktopPetMode& previous)
{
    const auto current = mode();
    if (!current.monitorsRules() || (previous.notifyAstrBot && !current.notifyAstrBot)) {
        astrBotNotifier_->cancelPending();
        astrBotStatus_->clear();
    } else if (!previous.monitorsRules()) {
        astrBotStatus_->clear();
    }
    if (!current.monitorsRules()) {
        petWindow_->clearMessage();
        activeTriggerMessages_.clear();
        activeTriggerAccountTitles_.clear();
    }
    refreshModeControls();
    saveSettings();
    emit modeChanged(current);
}

void DesktopPetPage::refreshModeControls()
{
    const auto& current = modes_.activeMode();
    const QSignalBlocker comboBlocker(modeCombo_);
    if (modeCombo_->count() != modes_.modes.size()) {
        modeCombo_->clear();
        for (const auto& entry : std::as_const(modes_.modes)) {
            modeCombo_->addItem(desktopPetModeIcon(entry.color), entry.name, entry.id);
        }
    } else {
        modeCombo_->setItemText(modes_.activeIndex, current.name);
        modeCombo_->setItemIcon(modes_.activeIndex, desktopPetModeIcon(current.color));
    }
    modeCombo_->setCurrentIndex(modes_.activeIndex);
    deleteModeButton_->setEnabled(modes_.modes.size() > 1);
    modeName_->setText(current.name);
    modeColor_->setIcon(desktopPetModeIcon(current.color));
    modeColor_->setText(QStringLiteral("边框颜色 %1").arg(current.color.name().toUpper()));
    const auto check = [](QCheckBox* box, bool checked) {
        const QSignalBlocker blocker(box);
        box->setChecked(checked);
    };
    check(showReplicas_, current.showReplicas);
    check(monitorLogic_, current.monitorLogic);
    check(triggerLogic_, current.triggerLogic);
    check(allowJump_, current.allowJump);
    check(notifyAstrBot_, current.notifyAstrBot);
    triggerLogic_->setEnabled(current.monitorsRules());
    allowJump_->setEnabled(current.executesRules());
    notifyAstrBot_->setEnabled(current.monitorsRules());
    localMessagesEnabled_->setEnabled(current.monitorsRules());
    astrBotTestButton_->setEnabled(current.monitorsRules());
    if (!current.monitorsRules()) {
        modeDescription_->setText(QStringLiteral("监控已关闭，规则动作、桌宠提示和 AstrBot 通知均已停止。"));
        astrBotStatus_->setText(QStringLiteral("请先开启图色逻辑监控，再发送测试消息。"));
    } else {
        modeDescription_->setText(current.executesRules()
            ? QStringLiteral("按规则执行动作。自动切窗还需开启“快捷功能键”→“自动切屏”中的“图色逻辑触发时切换到源窗口”。")
            : QStringLiteral("只监控条件并按设置提醒，不执行规则动作、自动切窗或槽位跳转。"));
        if (astrBotStatus_->text().isEmpty()) {
            astrBotStatus_->setText(QStringLiteral("配置完成后可发送测试消息，无需开启自动推送。"));
        }
    }
    petWindow_->setModes(modes_.modes);
    petWindow_->setMode(current);
}
