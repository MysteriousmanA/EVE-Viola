#include "ui/replica_row.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

void ReplicaRow::buildContentLayout()
{
    contentHost_ = new QWidget;
    auto* grid = new QGridLayout(contentHost_);
    grid->setContentsMargins(8, 4, 8, 6);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(6);
    grid->addWidget(new QLabel(QStringLiteral("源窗口")), 0, 0);
    grid->addWidget(sourceCombo_, 0, 1);
    grid->addWidget(new QLabel(QStringLiteral("区域预设")), 0, 2);
    grid->addWidget(regionPresetCombo_, 0, 3);
    grid->addWidget(savePresetButton_, 0, 4);
    grid->addWidget(new QLabel(QStringLiteral("截取区域")), 1, 0);
    grid->addWidget(regionEdit_, 1, 1);
    grid->addWidget(regionRecaptureButton_, 1, 2);
    grid->addWidget(new QLabel(QStringLiteral("统计间隔")), 2, 0);
    grid->addWidget(statisticsInterval_, 2, 1);
    grid->addWidget(new QLabel(QStringLiteral("当前位置")), 1, 3);
    grid->addWidget(positionEdit_, 1, 4);
    grid->addWidget(new QLabel(QStringLiteral("当前尺寸")), 2, 3);
    grid->addWidget(sizeEdit_, 2, 4);
    grid->addWidget(new QLabel(QStringLiteral("缩放系数")), 3, 0);
    grid->addWidget(scaleEdit_, 3, 1);
    grid->addWidget(copyButton_, 3, 3);
    grid->addWidget(closeButton_, 3, 4);
    colorLogicSummary_ = new QLabel;
    colorLogicSummary_->setObjectName(QStringLiteral("colorLogicSummary"));
    colorLogicSummary_->setWordWrap(true);
    colorLogicSummary_->hide();
    grid->addWidget(colorLogicSummary_, 4, 0, 1, 5);
    contentHost_->hide();
}

void ReplicaRow::buildRowLayout()
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 3, 5, 3);
    layout->setSpacing(3);
    collapseButton_->setProperty("roleHeader", true);
    layout->addWidget(collapseButton_);

    compactRow_ = new QWidget;
    auto* summary = new QHBoxLayout(compactRow_);
    summary->setContentsMargins(8, 1, 4, 1);
    summary->setSpacing(10);
    summary->addWidget(badge_);
    regionLabel_ = new QLabel(currentRegionFilterName());
    regionLabel_->setObjectName(QStringLiteral("replicaRegionName"));
    regionLabel_->setTextFormat(Qt::PlainText);
    regionLabel_->setMinimumWidth(48);
    regionLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    summary->addWidget(regionLabel_, 1);
    summary->addWidget(pixelStatisticsHost_);
    summary->addWidget(statisticsStatus_);
    summary->addWidget(visibilityCheckBox_);
    detailsButton_ = new QPushButton(QStringLiteral("详情"));
    detailsButton_->setObjectName(QStringLiteral("replicaDetailsToggle"));
    detailsButton_->setCheckable(true);
    connect(detailsButton_, &QPushButton::toggled, this, [this](bool open) {
        detailsButton_->setText(open ? QStringLiteral("收起详情") : QStringLiteral("详情"));
        contentHost_->setVisible(open && !collapsed_);
    });
    summary->addWidget(detailsButton_);
    layout->addWidget(compactRow_);
    layout->addWidget(contentHost_);

    auto* collapsedLayout = new QHBoxLayout;
    collapsedPixelStatistics_ = new QLabel;
    collapsedPixelStatistics_->setObjectName(QStringLiteral("collapsedPixelStatistics"));
    collapsedPixelStatistics_->setTextFormat(Qt::PlainText);
    collapsedPixelStatistics_->setWordWrap(true);
    collapsedPixelStatistics_->installEventFilter(this);
    collapsedPixelStatistics_->hide();
    collapsedLayout->addWidget(collapsedPixelStatistics_, 1);
    collapsedStatisticsStatus_ = new QLabel;
    collapsedStatisticsStatus_->setObjectName(QStringLiteral("collapsedStatisticsStatus"));
    collapsedStatisticsStatus_->setAccessibleName(QStringLiteral("统计状态"));
    collapsedStatisticsStatus_->hide();
    collapsedLayout->addWidget(collapsedStatisticsStatus_);
    collapsedLayout->addWidget(syncActionRow_);
    layout->addLayout(collapsedLayout);
    setGroupPresentation(true, 1);
}

void ReplicaRow::setColorLogicSummary(const QString& text)
{
    const QString summary = text == QStringLiteral("未被图色逻辑引用") ? QString{} : text;
    colorLogicSummary_->setText(summary);
    colorLogicSummary_->setVisible(!summary.isEmpty());
    colorLogicSummary_->setToolTip(QStringLiteral("在“图色逻辑”页中配置小窗条件槽和执行小窗。"));
}
