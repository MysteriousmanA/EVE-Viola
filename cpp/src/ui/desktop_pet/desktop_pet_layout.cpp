#include "ui/desktop_pet_page.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QTableWidget>
#include <QVBoxLayout>
#include "ui/desktop_pet/avatar_crop_widget.h"
#include "ui/desktop_pet/avatar_preview_widget.h"

#include "ui/desktop_pet/desktop_pet_constants.h"
#include "ui/replica_row/scroll_passthrough_controls.h"

using namespace DesktopPetUi;

namespace {

QLabel* makeSectionTitle(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("petSectionTitle"));
    return label;
}

QLabel* makeMutedText(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("muted"));
    label->setWordWrap(true);
    return label;
}

QFrame* addCollapsibleSection(QVBoxLayout* layout, const QString& title,
                              const QString& toggleName, const QString& panelName)
{
    auto* toggle = new QPushButton(layout->parentWidget());
    toggle->setObjectName(toggleName);
    toggle->setCheckable(true);
    layout->addWidget(toggle);

    auto* panel = new QFrame(layout->parentWidget());
    panel->setObjectName(panelName);
    layout->addWidget(panel);
    const auto setExpanded = [toggle, panel, title](bool expanded) {
        toggle->setText((expanded ? QStringLiteral("▼  ") : QStringLiteral("▶  ")) + title);
        panel->setVisible(expanded);
    };
    QObject::connect(toggle, &QPushButton::toggled, panel, setExpanded);
    setExpanded(false);
    return panel;
}

} // namespace

std::pair<QLabel*, QLabel*> DesktopPetPage::buildLayout()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    auto* scrollArea = new QScrollArea(this);
    scrollArea->setObjectName(QStringLiteral("desktopPetPageScrollArea"));
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidgetResizable(true);
    rootLayout->addWidget(scrollArea);
    auto* content = new QWidget(scrollArea);
    scrollArea->setWidget(content);
    auto* pageLayout = new QVBoxLayout(content);
    pageLayout->setContentsMargins(12, 10, 12, 10);
    pageLayout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("摸鱼桌宠"), content);
    title->setObjectName(QStringLiteral("sectionTitle"));
    pageLayout->addWidget(title);
    auto* statusRow = new QHBoxLayout;
    statusLabel_ = makeMutedText(QStringLiteral("展开“外观设置”选择头像，然后启用桌宠。"), content);
    statusLabel_->setObjectName(QStringLiteral("desktopPetStatus"));
    statusRow->addWidget(statusLabel_, 1);
    petButton_ = new QPushButton(QStringLiteral("启用桌宠"), content);
    petButton_->setObjectName(QStringLiteral("desktopPetToggle"));
    petButton_->setProperty("accent", true);
    petButton_->setEnabled(false);
    statusRow->addWidget(petButton_);
    pageLayout->addLayout(statusRow);
    pageLayout->addWidget(makeMutedText(
        QStringLiteral("启用后，下次启动软件会自动显示桌宠。拖动头像可移动，单击查看最近 10 条触发记录，滚轮调整大小，右键打开模式菜单。"),
        content));

    auto* modeRow = new QHBoxLayout;
    auto* modeLabel = new QLabel(QStringLiteral("当前模式"), content);
    modeCombo_ = new ReplicaRowUi::ScrollPassthroughCombo(content);
    modeCombo_->setObjectName(QStringLiteral("desktopPetMode"));
    modeCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    modeLabel->setBuddy(modeCombo_);
    modeRow->addWidget(modeLabel);
    modeRow->addWidget(modeCombo_, 1);
    pageLayout->addLayout(modeRow);

    auto* modePanel = addCollapsibleSection(pageLayout, QStringLiteral("运行模式"),
        QStringLiteral("desktopPetModeToggle"), QStringLiteral("desktopPetModePanel"));
    buildModeSettings(modePanel);

    auto* surface = addCollapsibleSection(pageLayout, QStringLiteral("外观设置"),
        QStringLiteral("desktopPetAppearanceToggle"), QStringLiteral("desktopPetEditorPanel"));
    auto* surfaceLayout = new QHBoxLayout(surface);
    surfaceLayout->setContentsMargins(18, 16, 18, 16);
    surfaceLayout->setSpacing(20);

    auto* editor = new QWidget(surface);
    auto* editorLayout = new QVBoxLayout(editor);
    editorLayout->setContentsMargins(0, 0, 0, 0);
    editorLayout->setSpacing(10);
    auto* imageRow = new QHBoxLayout;
    uploadButton_ = new QPushButton(QStringLiteral("选择图片"), editor);
    uploadButton_->setObjectName(QStringLiteral("desktopPetUploadImage"));
    imageNameLabel_ = makeMutedText(QStringLiteral("支持 PNG、JPG、BMP 和 WebP"), editor);
    imageNameLabel_->setObjectName(QStringLiteral("desktopPetImageName"));
    imageRow->addWidget(uploadButton_);
    imageRow->addWidget(imageNameLabel_, 1);
    editorLayout->addLayout(imageRow);

    cropWidget_ = new AvatarCropWidget(editor);
    auto* cropRow = new QHBoxLayout;
    cropRow->addStretch(1);
    cropRow->addWidget(cropWidget_);
    cropRow->addStretch(1);
    editorLayout->addLayout(cropRow, 1);

    auto* zoomRow = new QHBoxLayout;
    auto* zoomLabel = new QLabel(QStringLiteral("图片缩放"), editor);
    zoomLabel->setObjectName(QStringLiteral("muted"));
    zoomSlider_ = new QSlider(Qt::Horizontal, editor);
    zoomSlider_->setObjectName(QStringLiteral("desktopPetZoom"));
    zoomSlider_->setRange(100, 300);
    zoomSlider_->setValue(100);
    auto* zoomValue = new QLabel(editor);
    zoomValue->setObjectName(QStringLiteral("desktopPetZoomValue"));
    zoomValue->setMinimumWidth(42);
    zoomRow->addWidget(zoomLabel);
    zoomRow->addWidget(zoomSlider_, 1);
    zoomRow->addWidget(zoomValue);
    editorLayout->addLayout(zoomRow);
    surfaceLayout->addWidget(editor, 3);

    auto* settings = new QWidget(surface);
    auto* settingsLayout = new QVBoxLayout(settings);
    settingsLayout->setContentsMargins(0, 0, 0, 0);
    settingsLayout->setSpacing(9);
    settingsLayout->addWidget(makeSectionTitle(QStringLiteral("头像预览"), settings));
    previewWidget_ = new AvatarPreviewWidget(settings);
    auto* previewRow = new QHBoxLayout;
    previewRow->addStretch(1);
    previewRow->addWidget(previewWidget_);
    previewRow->addStretch(1);
    settingsLayout->addLayout(previewRow);

    auto* sizeLabel = new QLabel(QStringLiteral("桌宠大小"), settings);
    sizeLabel->setObjectName(QStringLiteral("muted"));
    settingsLayout->addWidget(sizeLabel);
    auto* sizeRow = new QHBoxLayout;
    sizeSlider_ = new QSlider(Qt::Horizontal, settings);
    sizeSlider_->setObjectName(QStringLiteral("desktopPetSize"));
    sizeSlider_->setRange(kPetSizeMinimum, kPetSizeMaximum);
    sizeSlider_->setValue(128);
    auto* sizeValue = new QLabel(settings);
    sizeValue->setObjectName(QStringLiteral("desktopPetSizeValue"));
    sizeValue->setMinimumWidth(54);
    sizeRow->addWidget(sizeSlider_, 1);
    sizeRow->addWidget(sizeValue);
    settingsLayout->addLayout(sizeRow);

    localMessagesEnabled_ = new QCheckBox(QStringLiteral("在桌宠下方显示提示"), settings);
    localMessagesEnabled_->setObjectName(QStringLiteral("desktopPetLocalMessagesEnabled"));
    localMessagesEnabled_->setChecked(true);
    settingsLayout->addWidget(localMessagesEnabled_);

    settingsLayout->addStretch(1);
    surfaceLayout->addWidget(settings, 2);

    auto* astrBotPanel = addCollapsibleSection(pageLayout, QStringLiteral("AstrBot配置"),
        QStringLiteral("desktopPetAstrBotToggle"), QStringLiteral("desktopPetAstrBotPanel"));
    buildAstrBotSettings(astrBotPanel);

    auto* rulesPanel = addCollapsibleSection(pageLayout, QStringLiteral("图色逻辑触发文案"),
        QStringLiteral("desktopPetRulesToggle"), QStringLiteral("desktopPetRulesPanel"));
    auto* rulesLayout = new QVBoxLayout(rulesPanel);
    rulesLayout->setContentsMargins(18, 16, 18, 16);
    rulesLayout->setSpacing(10);
    rulesLayout->addWidget(makeMutedText(
        QStringLiteral("每条规则可填写最多 120 字，留空则跳过提示。提示优先显示在“多开管理”设置的账号昵称。"),
        rulesPanel));
    rulesEmptyState_ = makeMutedText(
        QStringLiteral("还没有图色逻辑规则，请先在“图色逻辑”页新增规则。"), rulesPanel);
    rulesEmptyState_->setObjectName(QStringLiteral("desktopPetRulesEmptyState"));
    rulesLayout->addWidget(rulesEmptyState_);
    rulesTable_ = new QTableWidget(0, 2, rulesPanel);
    rulesTable_->setObjectName(QStringLiteral("desktopPetRuleMessages"));
    rulesTable_->setHorizontalHeaderLabels({
        QStringLiteral("图色逻辑规则"), QStringLiteral("触发提示文案")});
    rulesTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    rulesTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    rulesTable_->verticalHeader()->hide();
    rulesTable_->setSelectionMode(QAbstractItemView::NoSelection);
    rulesTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    rulesTable_->setAlternatingRowColors(true);
    rulesTable_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    rulesTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    rulesTable_->hide();
    rulesLayout->addWidget(rulesTable_);
    pageLayout->addStretch(1);
    return {zoomValue, sizeValue};
}
