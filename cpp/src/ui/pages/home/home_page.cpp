#include "ui/pages/home/home_page.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

HomePage::HomePage(QWidget *parent) : QWidget(parent)
{
    auto *page = this;
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);

    auto *scroll = new QScrollArea(page);
    scroll->setObjectName(QStringLiteral("homeScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *content = new QWidget;
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(12);
    layout->setSizeConstraint(QLayout::SetMinimumSize);

    auto *title = new QLabel(QStringLiteral("小窗管理"));
    title->setObjectName(QStringLiteral("title"));
    auto *description = new QLabel(QStringLiteral("生成小窗后，右键小窗选择 EVE 客户端。打开“小窗列表”可单独管理显示和像素统计。"));
    description->setObjectName(QStringLiteral("muted"));
    description->setWordWrap(true);
    layout->addWidget(title);
    layout->addWidget(description);

    auto *actionBar = new QHBoxLayout;
    auto *createButton = new QPushButton(QStringLiteral("＋ 生成小窗"));
    createButton->setObjectName(QStringLiteral("createButton"));
    createButton->setCursor(Qt::PointingHandCursor);
    connect(createButton, &QPushButton::clicked, this, [this] { emit createRequested(); });
    auto *closeAllButton = new QPushButton(QStringLiteral("关闭所有小窗"));
    closeAllButton->setObjectName(QStringLiteral("closeAllButton"));
    closeAllButton->setCursor(Qt::PointingHandCursor);
    connect(closeAllButton, &QPushButton::clicked, this, [this] { emit closeAllRequested(); });
    countLabel_ = new QLabel(QStringLiteral("0 个小窗"));
    countLabel_->setObjectName(QStringLiteral("count"));
    actionBar->addWidget(createButton);
    actionBar->addWidget(closeAllButton);
    actionBar->addStretch(1);
    actionBar->addWidget(countLabel_);
    layout->addLayout(actionBar);

    auto *managementDivider = new QFrame;
    managementDivider->setFrameShape(QFrame::HLine);
    managementDivider->setObjectName(QStringLiteral("homeDivider"));
    layout->addWidget(managementDivider);

    auto *softwareOptionsTitle = new QLabel(QStringLiteral("软件选项"));
    softwareOptionsTitle->setObjectName(QStringLiteral("softwareOptionsTitle"));
    auto *softwareOptionsDescription = new QLabel(QStringLiteral("修改后立即生效并自动保存。"));
    softwareOptionsDescription->setObjectName(QStringLiteral("muted"));
    softwareOptionsDescription->setWordWrap(true);

    auto *softwareOptionsPanel = new QFrame;
    softwareOptionsPanel->setObjectName(QStringLiteral("softwareOptionsPanel"));
    auto *options = new QVBoxLayout(softwareOptionsPanel);
    options->setContentsMargins(16, 14, 16, 14);
    options->setSpacing(12);

    keepInTrayCheckBox_ = new QCheckBox(QStringLiteral("保留到托盘"));
    keepInTrayCheckBox_->setObjectName(QStringLiteral("keepInTray"));
    keepInTrayCheckBox_->setToolTip(QStringLiteral("关闭主窗口时最小化到系统托盘，小窗继续运行"));
    connect(keepInTrayCheckBox_, &QCheckBox::toggled, this,
            [this](bool checked) { emit keepInTrayChanged(checked); });
    restoreWindowsWithGameCheckBox_ = new QCheckBox(QStringLiteral("随游戏恢复窗口"));
    restoreWindowsWithGameCheckBox_->setObjectName(QStringLiteral("restoreWindowsWithGame"));
    restoreWindowsWithGameCheckBox_->setToolTip(
        QStringLiteral("游戏进程启动后，按勾选预设恢复因缺少源进程而未启用的小窗及其位置"));
    connect(restoreWindowsWithGameCheckBox_, &QCheckBox::toggled, this,
            [this](bool checked) { emit restoreWithGameChanged(checked); });
    raiseReplicaOnClickCheckBox_ = new QCheckBox(QStringLiteral("点击小窗时置于最前"));
    raiseReplicaOnClickCheckBox_->setObjectName(QStringLiteral("raiseReplicaOnClick"));
    raiseReplicaOnClickCheckBox_->setToolTip(QStringLiteral(
        "仅调整小窗之间的层级，不改变源进程窗口的置顶状态；关闭后点击仍会跳转源窗口"));
    connect(raiseReplicaOnClickCheckBox_, &QCheckBox::toggled, this,
            [this](bool checked) { emit raiseOnClickChanged(checked); });

    auto *themeRow = new QHBoxLayout;
    auto *themeLabel = new QLabel(QStringLiteral("主题设置"));
    themeChoice_ = new QComboBox;
    themeChoice_->setObjectName(QStringLiteral("themeChoice"));
    themeChoice_->addItem(QStringLiteral("黑色"), QVariant::fromValue(AppTheme::Black));
    themeChoice_->addItem(QStringLiteral("白色"), QVariant::fromValue(AppTheme::White));
    themeLabel->setBuddy(themeChoice_);
    themeChoice_->setAccessibleName(themeLabel->text());
    themeRow->addWidget(themeLabel);
    themeRow->addWidget(themeChoice_);
    themeRow->addStretch();
    options->addLayout(themeRow);
    connect(themeChoice_, &QComboBox::currentIndexChanged, this, [this] {
        emit themeChanged(themeChoice_->currentData().value<AppTheme>());
    });
    options->addWidget(keepInTrayCheckBox_);
    options->addWidget(restoreWindowsWithGameCheckBox_);
    options->addWidget(raiseReplicaOnClickCheckBox_);
    auto *captureRow = new QHBoxLayout;
    auto *captureLabel = new QLabel(QStringLiteral("监测截图方式"));
    captureBackend_ = new QComboBox;
    captureBackend_->setObjectName(QStringLiteral("statisticsCaptureBackend"));
    captureBackend_->addItem(QStringLiteral("WGC 局部读取（默认）"), true);
    captureBackend_->addItem(QStringLiteral("原方式（备用）"), false);
    captureLabel->setBuddy(captureBackend_);
    captureBackend_->setToolTip(QStringLiteral(
        "仅影响像素监测，小窗显示和框选保持不变。WGC 会尝试隐藏黄色边框，"
        "未获系统许可时保留边框并继续采样。"
        "捕获失败时自动改用原方式，30 秒后按采样间隔重试。"));
    captureStatus_ = new QLabel;
    captureStatus_->setObjectName(QStringLiteral("statisticsCaptureStatus"));
    captureStatus_->setWordWrap(true);
    refreshCaptureStatus();
    captureRow->addWidget(captureLabel);
    captureRow->addWidget(captureBackend_);
    captureRow->addWidget(captureStatus_, 1);
    options->addLayout(captureRow);
    connect(captureBackend_, &QComboBox::currentIndexChanged, this, [this] {
        setCaptureStatus({});
        emit graphicsCaptureChanged(captureBackend_->currentData().toBool());
    });

    auto *presetTitle = new QLabel(QStringLiteral("小窗布局预设"));
    presetTitle->setObjectName(QStringLiteral("presetSectionTitle"));
    layout->addWidget(presetTitle);
    auto *presetDescription =
        new QLabel(QStringLiteral("保存或加载整套小窗配置。点选预设名称左侧的圆圈，可设为启动时自动加载。"));
    presetDescription->setObjectName(QStringLiteral("muted"));
    presetDescription->setWordWrap(true);
    layout->addWidget(presetDescription);

    presetButtonGroup_ = new QButtonGroup(this);
    presetButtonGroup_->setExclusive(true);
    auto *presetsContainer = new QWidget;
    auto *presetsLayout = new QVBoxLayout(presetsContainer);
    presetsLayout->setContentsMargins(0, 0, 0, 0);
    presetsLayout->setSpacing(6);
    for (int slot = 0; slot < kPresetCount; ++slot) {
        buildPresetBar(slot, presetsLayout);
    }
    layout->addWidget(presetsContainer);

    auto *divider = new QFrame;
    divider->setFrameShape(QFrame::HLine);
    divider->setObjectName(QStringLiteral("homeDivider"));
    layout->addWidget(divider);
    layout->addWidget(softwareOptionsTitle);
    layout->addWidget(softwareOptionsDescription);
    layout->addWidget(softwareOptionsPanel);
    layout->addStretch(1);

    scroll->setWidget(content);
    pageLayout->addWidget(scroll);
}
void HomePage::buildPresetBar(int slot, QVBoxLayout *parent)
{
    auto *bar = new QHBoxLayout;
    bar->setSpacing(8);

    presetRadio_[slot] = new QRadioButton;
    presetRadio_[slot]->setObjectName(QStringLiteral("presetDefault%1").arg(slot + 1));
    presetRadio_[slot]->setToolTip(QStringLiteral("勾选后作为默认启动预设"));
    presetButtonGroup_->addButton(presetRadio_[slot]);

    presetNameLabel_[slot] = new QLabel;
    presetNameLabel_[slot]->setObjectName(QStringLiteral("presetName"));
    presetNameLabel_[slot]->setTextFormat(Qt::PlainText);
    presetNameLabel_[slot]->setWordWrap(true);
    auto nameSizePolicy = presetNameLabel_[slot]->sizePolicy();
    nameSizePolicy.setHorizontalPolicy(QSizePolicy::Ignored);
    presetNameLabel_[slot]->setSizePolicy(nameSizePolicy);

    auto *renameButton = new QPushButton(QStringLiteral("改名"));
    renameButton->setObjectName(QStringLiteral("renamePreset%1").arg(slot + 1));
    auto *saveButton = new QPushButton(QStringLiteral("保存"));
    saveButton->setObjectName(QStringLiteral("savePreset%1").arg(slot + 1));
    auto *loadButton = new QPushButton(QStringLiteral("加载"));
    loadButton->setObjectName(QStringLiteral("loadPreset%1").arg(slot + 1));
    auto *deleteButton = new QPushButton(QStringLiteral("删除"));
    deleteButton->setObjectName(QStringLiteral("deletePreset%1").arg(slot + 1));

    connect(renameButton, &QPushButton::clicked, this,
            [this, slot] { emit renamePresetRequested(slot); });
    connect(saveButton, &QPushButton::clicked, this,
            [this, slot] { emit savePresetRequested(slot); });
    connect(loadButton, &QPushButton::clicked, this,
            [this, slot] { emit loadPresetRequested(slot); });
    connect(deleteButton, &QPushButton::clicked, this,
            [this, slot] { emit deletePresetRequested(slot); });
    connect(presetRadio_[slot], &QRadioButton::toggled, this, [this, slot](bool checked) {
        if (checked) {
            emit defaultPresetRequested(slot);
        }
    });

    bar->addWidget(presetRadio_[slot]);
    bar->addWidget(presetNameLabel_[slot], 1);
    bar->addWidget(renameButton);
    bar->addWidget(saveButton);
    bar->addWidget(loadButton);
    bar->addWidget(deleteButton);
    parent->addLayout(bar);
}

void HomePage::setPresets(const std::array<PresetConfig, kPresetCount> &presets, int defaultPresetSlot)
{
    for (int slot = 0; slot < kPresetCount; ++slot) {
        const PresetConfig &preset = presets[slot];
        const QString name = preset.name.isEmpty() ? QStringLiteral("预设 %1").arg(slot + 1)
                                                    : preset.name;
        presetNameLabel_[slot]->setText(name);
        presetNameLabel_[slot]->setToolTip(name);
        presetRadio_[slot]->setAccessibleName(QStringLiteral("将“%1”设为启动预设").arg(name));
        const bool isDefault = defaultPresetSlot == slot + 1;
        const QSignalBlocker blocker(presetRadio_[slot]);
        presetRadio_[slot]->setChecked(isDefault);
    }
}

void HomePage::setSamplingActive(bool active)
{
    if (samplingActive_ == active) { return; }
    samplingActive_ = active;
    refreshCaptureStatus();
}

void HomePage::setCaptureStatus(const QString &message)
{
    // RegionReadback suppresses duplicate messages across sampling pauses.
    lastCaptureStatus_ = message;
    refreshCaptureStatus();
}

void HomePage::refreshCaptureStatus()
{
    if (!samplingActive_) {
        captureStatus_->setText(QStringLiteral(
            "当前没有采样任务。请检查逻辑是否生效、源窗口是否可用、统计间隔是否大于 0，以及是否处于免打扰模式。"));
    } else if (!lastCaptureStatus_.isEmpty()) {
        captureStatus_->setText(lastCaptureStatus_);
    } else {
        captureStatus_->setText(captureBackend_->currentData().toBool()
            ? QStringLiteral("等待下一次采样") : QStringLiteral("已选择原方式"));
    }
}

void HomePage::setOptions(HomeOptions options)
{
    {
        const QSignalBlocker blocker(themeChoice_);
        themeChoice_->setCurrentIndex(themeChoice_->findData(QVariant::fromValue(options.theme)));
    }
    if (captureBackend_->currentData().toBool() != options.useGraphicsCapture) {
        const QSignalBlocker blocker(captureBackend_);
        captureBackend_->setCurrentIndex(captureBackend_->findData(options.useGraphicsCapture));
        setCaptureStatus({});
    }
    {
        const QSignalBlocker blocker(keepInTrayCheckBox_);
        keepInTrayCheckBox_->setChecked(options.keepInTray);
    }
    {
        const QSignalBlocker blocker(restoreWindowsWithGameCheckBox_);
        restoreWindowsWithGameCheckBox_->setChecked(options.restoreWindowsWithGame);
    }
    {
        const QSignalBlocker blocker(raiseReplicaOnClickCheckBox_);
        raiseReplicaOnClickCheckBox_->setChecked(options.raiseReplicaOnClick);
    }
}

void HomePage::setReplicaCount(int count)
{
    countLabel_->setText(QStringLiteral("%1 个小窗").arg(count));
}
