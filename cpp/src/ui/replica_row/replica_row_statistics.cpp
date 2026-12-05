#include "ui/replica_row.h"

#include <QComboBox>
#include <QEvent>
#include <QLabel>
#include <QGridLayout>
#include <QPushButton>
#include <QStringList>
#include <QStyle>
#include "config/config_validation.h"
#include "features/replica/pixel_statistics.h"
#include "ui/replica_row/scroll_passthrough_controls.h"
#include "ui/pixel_color_editor.h"

using namespace ReplicaRowUi;

void ReplicaRow::initializeStatisticsControls()
{
    pixelStatisticsHost_ = new QWidget(this);
    pixelStatisticsHost_->installEventFilter(this);
    new QGridLayout(pixelStatisticsHost_);
    setStatisticsColors(statisticsColors_);

    statisticsStatus_ = new QLabel(QStringLiteral("未统计"));
    statisticsStatus_->setObjectName(QStringLiteral("statisticsStatus"));
    statisticsStatus_->setAccessibleName(QStringLiteral("统计状态"));
    statisticsStatus_->setAlignment(Qt::AlignCenter);
    statisticsStatus_->setToolTip(QStringLiteral(
        "统计中表示已开始周期采样。没有生效的逻辑使用此区域、源窗口不可用、"
        "统计间隔为 0 或处于免打扰模式时，显示未统计。"));

    statisticsInterval_ = new ScrollPassthroughCombo;
    statisticsInterval_->setObjectName(QStringLiteral("statisticsInterval"));
    statisticsInterval_->setToolTip(QStringLiteral(
        "仅当正在运行的逻辑使用此小窗判断条件时才统计像素。间隔设为 0 可关闭统计。"
        "同一游戏窗口的统计截图至少间隔 1.5 秒，多个到期区域共用截图。"));
    statisticsInterval_->addItem(statisticsIntervalLabel(kStatisticsIntervalDisabledMs),
        kStatisticsIntervalDisabledMs);
    for (int milliseconds = kStatisticsIntervalMinimumMs;
         milliseconds <= kStatisticsIntervalMaximumMs;
         milliseconds += kStatisticsIntervalStepMs) {
        statisticsInterval_->addItem(
            statisticsIntervalLabel(milliseconds), milliseconds);
    }
    statisticsInterval_->setCurrentIndex(
        statisticsInterval_->findData(kDefaultStatisticsIntervalMs));
    connect(
        statisticsInterval_,
        &QComboBox::currentIndexChanged,
        this,
        [this](int) {
            emit statisticsIntervalChanged(statisticsInterval_->currentData().toInt());
        });
}

static void showSamplingStatus(QLabel* label, bool active, const QString& text)
{
    label->setText(text);
    if (label->property("sampling").toBool() == active) { return; }
    label->setProperty("sampling", active);
    label->style()->unpolish(label);
    label->style()->polish(label);
    label->update();
}

void ReplicaRow::updateCollapsedStatus(int active, int total, const QString& details)
{
    const QString text = active == 0 ? QStringLiteral("未统计")
        : total == 1 ? QStringLiteral("统计中")
                     : QStringLiteral("统计中 %1/%2").arg(active).arg(total);
    showSamplingStatus(collapsedStatisticsStatus_, active > 0, text);
    collapsedStatisticsStatus_->setToolTip(details);
}

void ReplicaRow::setSamplingActive(bool active)
{
    if (samplingActive_ == active) { return; }
    samplingActive_ = active;
    showSamplingStatus(statisticsStatus_, active, active ? QStringLiteral("统计中") : QStringLiteral("未统计"));
    if (collapsed_) { updateCollapsedStatus(active, 1, statisticsStatus_->toolTip()); }
    emit samplingActiveChanged();
}

void ReplicaRow::setPixelStatistics(qint64 redCount, qint64 whiteCount)
{
    setColorStatistics(PixelStatistics{0, redCount, whiteCount});
}

void ReplicaRow::setStatisticsColors(const QList<PixelColorTarget>& colors)
{
    latestStatistics_.reset();
    statisticsColors_ = normalizedPixelColorTargets(colors);
    qDeleteAll(pixelStatisticsLabels_);
    pixelStatisticsLabels_.clear();
    displayedStatisticsCounts_ = QList<qsizetype>(statisticsColors_.size(), -1);
    auto* layout = static_cast<QGridLayout*>(pixelStatisticsHost_->layout());
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setHorizontalSpacing(12);
    for (qsizetype index = 0; index < statisticsColors_.size(); ++index) {
        const auto& target = statisticsColors_[index];
        auto* label = new QLabel(pixelStatisticsHost_);
        label->setText(target.color + QStringLiteral("像素：--"));
        if (target.color == QStringLiteral("红色")) { label->setObjectName(QStringLiteral("redPixelPercentage")); }
        else if (target.color == QStringLiteral("白色")) { label->setObjectName(QStringLiteral("whitePixelPercentage")); }
        else if (target.color == QStringLiteral("蓝色")) { label->setObjectName(QStringLiteral("bluePixelPercentage")); }
        else { label->setObjectName(QStringLiteral("customPixelCount%1").arg(index)); }
        label->setToolTip(target.tolerance < 0 ? QStringLiteral("使用预设颜色判定范围") :
                          QStringLiteral("%1；RGB 每通道容差：%2").arg(target.color).arg(target.tolerance));
        layout->addWidget(label, static_cast<int>(index / 3), static_cast<int>(index % 3));
        pixelStatisticsLabels_.append(label);
    }
    refreshStatisticsLabels();
}

void ReplicaRow::setColorStatistics(const PixelStatistics& statistics)
{
    latestStatistics_ = statistics;
    refreshStatisticsLabels();
}

void ReplicaRow::refreshStatisticsLabels()
{
    if (collapsedPixelStatistics_ && collapsedPixelStatistics_->isVisible()) {
        QStringList counts;
        for (const auto& target : statisticsColors_) {
            const auto count = latestStatistics_ ? latestStatistics_->count(target) : qsizetype{-1};
            counts.append(target.color + QStringLiteral("像素：") +
                          (count < 0 ? QStringLiteral("--") : QString::number(count)));
        }
        const QString text = counts.join(QStringLiteral("    "));
        if (collapsedPixelStatistics_->text() != text) {
            collapsedPixelStatistics_->setText(text);
        }
    }
    // Hidden pages retain only the latest result. Rule evaluation stays in
    // ReplicaWindow and is independent of label rendering.
    if (!pixelStatisticsHost_->isVisible()) { return; }
    for (qsizetype index = 0; index < statisticsColors_.size(); ++index) {
        const auto& target = statisticsColors_[index];
        const auto count = latestStatistics_ ? latestStatistics_->count(target) : qsizetype{-1};
        if (displayedStatisticsCounts_[index] == count) { continue; }
        displayedStatisticsCounts_[index] = count;
        pixelStatisticsLabels_[index]->setText(target.color + QStringLiteral("像素：") +
                                               (count < 0 ? QStringLiteral("--") : QString::number(count)));
    }
}

void ReplicaRow::clearPixelStatistics()
{
    latestStatistics_.reset();
    refreshStatisticsLabels();
}

bool ReplicaRow::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == pixelStatisticsHost_ || watched == collapsedPixelStatistics_)
        && event->type() == QEvent::Show) {
        refreshStatisticsLabels();
    }
    return QFrame::eventFilter(watched, event);
}

void ReplicaRow::setStatisticsInterval(int milliseconds)
{
    const int index = statisticsInterval_->findData(milliseconds);
    if (index >= 0 && statisticsInterval_->currentIndex() != index) {
        statisticsInterval_->setCurrentIndex(index);
    }
}
