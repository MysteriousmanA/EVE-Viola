#include "ui/replica_row.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include "features/replica_list/statistics_workload_estimator.h"

namespace {

QString formatEstimatedPixelRate(double pixelsPerSecond)
{
    if (pixelsPerSecond >= 1'000'000.0) {
        return QStringLiteral("%1 MP/s").arg(pixelsPerSecond / 1'000'000.0, 0, 'f', 2);
    }
    if (pixelsPerSecond >= 1000.0) {
        return QStringLiteral("%1 kP/s").arg(pixelsPerSecond / 1000.0, 0, 'f', 1);
    }
    return QStringLiteral("%1 P/s").arg(pixelsPerSecond, 0, 'f',
                                       pixelsPerSecond > 0.0 && pixelsPerSecond < 1.0 ? 2 : 1);
}

} // namespace

void ReplicaRow::initializeActionControls()
{
    closeButton_ = new QPushButton(QStringLiteral("关闭"));
    closeButton_->setObjectName(QStringLiteral("closeButton"));
    connect(closeButton_, &QPushButton::clicked, this, &ReplicaRow::closeRequested);

    copyButton_ = new QPushButton(QStringLiteral("复制"));
    copyButton_->setObjectName(QStringLiteral("copyReplica"));
    copyButton_->setToolTip(QStringLiteral("复制该小窗及其区域、图色逻辑配置"));
    connect(copyButton_, &QPushButton::clicked, this, &ReplicaRow::copyRequested);

    collapseButton_ = new QPushButton(QStringLiteral("折叠"));
    collapseButton_->setObjectName(QStringLiteral("collapseReplica"));
    collapseButton_->setCheckable(true);
    collapseButton_->setToolTip(QStringLiteral("折叠或展开这个角色的小窗"));
    connect(collapseButton_, &QPushButton::toggled, this, &ReplicaRow::setCollapsed);

    syncToButton_ = new QPushButton(QStringLiteral("同步到"));
    syncToButton_->setObjectName(QStringLiteral("syncReplicaGroupTo"));
    syncToButton_->setToolTip(QStringLiteral("将基于此源窗口的所有小窗切换到其他源窗口"));
    syncToButton_->hide();
    connect(syncToButton_, &QPushButton::clicked, this, &ReplicaRow::syncToRequested);

    performanceEstimateLabel_ = new QLabel;
    performanceEstimateLabel_->setObjectName(QStringLiteral("replicaPerformanceEstimate"));
    performanceEstimateLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    performanceEstimateLabel_->setToolTip(
        QStringLiteral("按源窗口的全部采样计划估算，包含筛选隐藏的区域。\n"
                       "捕获按最近一次成功截图的客户区尺寸计算，扫描按截图范围内的区域像素计算。\n"
                       "同一拍合并捕获和重复区域。实际吞吐受截图耗时、冷却和排队影响。\n"
                       "P/s 为像素/秒，kP/s 为千像素/秒，MP/s 为百万像素/秒。"));
    performanceEstimateLabel_->hide();
    syncActionRow_ = new QWidget;
    auto* syncActionLayout = new QHBoxLayout(syncActionRow_);
    syncActionLayout->setContentsMargins(0, 0, 0, 0);
    syncActionLayout->setSpacing(8);
    syncActionLayout->addWidget(performanceEstimateLabel_, 1);
    syncActionLayout->addWidget(syncToButton_);
    syncActionRow_->hide();
}

bool ReplicaRow::collapsed() const noexcept
{
    return collapsed_;
}

void ReplicaRow::setCollapsed(bool collapsed)
{
    if (collapsed_ == collapsed) {
        return;
    }
    collapsed_ = collapsed;
    collapseButton_->setChecked(collapsed);
    compactRow_->setVisible(!collapsed);
    contentHost_->setVisible(!collapsed && detailsButton_->isChecked());
    collapsedPixelStatistics_->setVisible(collapsed);
    if (collapsed) { updateCollapsedStatus(samplingActive_, 1, statisticsStatus_->toolTip()); }
    collapsedStatisticsStatus_->setVisible(collapsed);
    syncActionRow_->setVisible(collapsed);
    syncToButton_->setVisible(collapsed);
    performanceEstimateLabel_->setVisible(collapsed);
    emit collapseChanged(collapsed);
    updateGeometry();
}

void ReplicaRow::setCollapsedStatistics(
    int active, int total, const QString& details,
    const StatisticsWorkloadEstimate& workload)
{
    updateCollapsedStatus(active, total, details);
    if (!workload.samplingScheduled) {
        performanceEstimateLabel_->setText(QStringLiteral("性能预估\n统计未运行"));
    } else if (workload.capturePixelsPerSecond < 0.0) {
        performanceEstimateLabel_->setText(QStringLiteral("性能预估\n待获取截图尺寸"));
    } else {
        performanceEstimateLabel_->setText(QStringLiteral("性能预估\n捕获 %1 · 扫描 %2")
            .arg(formatEstimatedPixelRate(workload.capturePixelsPerSecond),
                 formatEstimatedPixelRate(workload.scanPixelsPerSecond)));
    }
}

void ReplicaRow::setGroupPresentation(bool first, int memberCount)
{
    collapseButton_->setVisible(first);
    if (!first) { return; }
    const QString role = sourceTitle_.isEmpty() ? QStringLiteral("未绑定角色") : sourceCombo_->currentText();
    collapseButton_->setText(QStringLiteral("%1   %2     ·     %3 个小窗")
        .arg(collapsed_ ? QStringLiteral("▸") : QStringLiteral("▾"), role).arg(memberCount));
}
