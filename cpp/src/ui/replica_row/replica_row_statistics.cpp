#include "ui/replica_row.h"

#include <QComboBox>
#include <QEvent>
#include <QLabel>
#include <QGridLayout>
#include <QHash>
#include <QPushButton>
#include <QStringList>
#include <QStyle>
#include <utility>
#include "config/config_validation.h"
#include "features/replica/pixel_statistics.h"
#include "ui/replica_row/scroll_passthrough_controls.h"
#include "ui/pixel_color_editor.h"

using namespace ReplicaRowUi;

namespace {
QString approximateColorName(const QColor& color)
{
    const int value = color.value();
    if (value < 26) { return QStringLiteral("黑色"); }
    if (color.saturation() < 32) {
        return value >= 225 ? QStringLiteral("白色") : QStringLiteral("灰色");
    }
    const int hue = color.hsvHue();
    if (hue < 15 || hue >= 345) { return QStringLiteral("红色"); }
    if (hue < 45) { return value < 160 ? QStringLiteral("棕色") : QStringLiteral("橙色"); }
    if (hue < 75) { return QStringLiteral("黄色"); }
    if (hue < 165) { return QStringLiteral("绿色"); }
    if (hue < 200) { return QStringLiteral("青色"); }
    if (hue < 255) { return QStringLiteral("蓝色"); }
    if (hue < 290) { return QStringLiteral("紫色"); }
    return hue < 320 ? QStringLiteral("品红色") : QStringLiteral("粉色");
}

QStringList pixelColorNames(const QList<PixelColorTarget>& targets)
{
    QStringList names;
    QHash<QString, int> totals;
    for (const auto& target : targets) {
        const auto name = target.color.startsWith(QLatin1Char('#'))
            ? approximateColorName(QColor(target.color)) + QLatin1Char('*') : target.color;
        names.append(name);
        ++totals[name];
    }
    QHash<QString, int> sequence;
    for (auto& name : names) {
        if (totals.value(name) > 1) {
            const int number = ++sequence[name];
            name += QString::number(number);
        }
    }
    return names;
}

QString pixelCountLabel(const QString& name, qsizetype count)
{
    return name + QStringLiteral("像素：") + (count < 0 ? QStringLiteral("--") : QString::number(count));
}
}

void ReplicaRow::initializeStatisticsControls()
{
    pixelStatisticsHost_ = new QWidget(this);
    pixelStatisticsHost_->installEventFilter(this);
    auto* layout = new QGridLayout(pixelStatisticsHost_);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setHorizontalSpacing(12);
    pixelStatisticsHost_->hide();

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
    if (statisticsColors_ == colors) { return; }
    // A rule switch can reuse the same sample. The window invalidates it separately
    // when the source, region or sampling targets change.
    statisticsColors_ = colors;
    pixelColorNames_ = pixelColorNames(colors);
    QStringList customDetails;
    qDeleteAll(pixelStatisticsLabels_);
    pixelStatisticsLabels_.clear();
    displayedStatisticsCounts_ = QList<qsizetype>(statisticsColors_.size(), -1);
    auto* layout = static_cast<QGridLayout*>(pixelStatisticsHost_->layout());
    for (qsizetype index = 0; index < statisticsColors_.size(); ++index) {
        const auto& target = statisticsColors_[index];
        auto* label = new QLabel(pixelStatisticsHost_);
        const auto& name = pixelColorNames_.at(index);
        label->setText(pixelCountLabel(name, -1));
        if (target.color == QStringLiteral("红色")) { label->setObjectName(QStringLiteral("redPixelPercentage")); }
        else if (target.color == QStringLiteral("白色")) { label->setObjectName(QStringLiteral("whitePixelPercentage")); }
        else if (target.color == QStringLiteral("蓝色")) { label->setObjectName(QStringLiteral("bluePixelPercentage")); }
        else { label->setObjectName(QStringLiteral("customPixelCount%1").arg(index)); }
        QString details = target.tolerance < 0 ? QStringLiteral("使用预设颜色判定范围") :
            QStringLiteral("%1  RGB 每通道容差 %2").arg(target.color).arg(target.tolerance);
        if (target.color.startsWith(QLatin1Char('#'))) {
            details = QStringLiteral("%1（自定义）  %2").arg(name, details);
            customDetails.append(details);
        }
        label->setToolTip(details);
        layout->addWidget(label, static_cast<int>(index / 3), static_cast<int>(index % 3));
        pixelStatisticsLabels_.append(label);
    }
    customColorDetails_ = customDetails.join(QLatin1Char('\n'));
    pixelStatisticsHost_->setVisible(!statisticsColors_.isEmpty());
    cachedPixelCounts_.clear();
    refreshStatisticsLabels();
    emit pixelCountsChanged();
}

void ReplicaRow::setColorStatistics(const PixelStatistics& statistics)
{
    latestStatistics_ = statistics;
    cachedPixelCounts_.clear();
    refreshStatisticsLabels();
    emit pixelCountsChanged();
}

QString ReplicaRow::pixelCountsText()
{
    // A sibling's update can repaint the whole group. Only format changed samples.
    if (!cachedPixelCounts_.isEmpty()) { return cachedPixelCounts_; }
    QStringList counts;
    for (qsizetype i = 0; i < statisticsColors_.size(); ++i) {
        const auto count = latestStatistics_ ? latestStatistics_->count(statisticsColors_.at(i)) : qsizetype{-1};
        counts.append(pixelCountLabel(pixelColorNames_.at(i), count));
    }
    cachedPixelCounts_ = counts.join(QStringLiteral("    "));
    return cachedPixelCounts_;
}

void ReplicaRow::setCollapsedMembers(const QList<ReplicaRow*>& members)
{
    QList<QPointer<ReplicaRow>> peers;
    for (auto* row : members) {
        if (row != this) { peers.append(row); }
    }
    if (peers != collapsedPeers_) {
        for (const auto& peer : std::as_const(collapsedPeers_)) {
            if (peer) { disconnect(peer, &ReplicaRow::pixelCountsChanged, this, &ReplicaRow::refreshCollapsedCounts); }
        }
        collapsedPeers_ = peers;
        for (const auto& peer : std::as_const(collapsedPeers_)) {
            connect(peer, &ReplicaRow::pixelCountsChanged, this, &ReplicaRow::refreshCollapsedCounts);
        }
    }
    refreshCollapsedCounts();
}

void ReplicaRow::refreshCollapsedCounts()
{
    if (!collapsedPixelStatistics_ || !collapsedPixelStatistics_->isVisible()) { return; }
    QStringList lines;
    QStringList details;
    const auto append = [&](ReplicaRow* row) {
        if (!row || row->statisticsColors_.isEmpty()) { return; }
        const auto prefix = collapsedPeers_.isEmpty() ? QString{} :
            QStringLiteral("#%1  %2    ").arg(row->replicaId(), 2, 10, QLatin1Char('0'))
                .arg(row->currentRegionFilterName());
        lines.append(prefix + row->pixelCountsText());
        if (!row->customColorDetails_.isEmpty()) { details.append(prefix + row->customColorDetails_); }
    };
    append(this);
    for (const auto& peer : std::as_const(collapsedPeers_)) { append(peer); }
    const auto text = lines.join(QLatin1Char('\n'));
    if (collapsedPixelStatistics_->text() != text) { collapsedPixelStatistics_->setText(text); }
    const auto tooltip = details.join(QLatin1Char('\n'));
    if (collapsedPixelStatistics_->toolTip() != tooltip) { collapsedPixelStatistics_->setToolTip(tooltip); }
}

void ReplicaRow::refreshStatisticsLabels()
{
    refreshCollapsedCounts();
    // Hidden pages retain only the latest result. Rule evaluation stays in
    // ReplicaWindow and is independent of label rendering.
    if (!pixelStatisticsHost_->isVisible()) { return; }
    for (qsizetype index = 0; index < statisticsColors_.size(); ++index) {
        const auto& target = statisticsColors_[index];
        const auto count = latestStatistics_ ? latestStatistics_->count(target) : qsizetype{-1};
        if (displayedStatisticsCounts_[index] == count) { continue; }
        displayedStatisticsCounts_[index] = count;
        pixelStatisticsLabels_[index]->setText(pixelCountLabel(pixelColorNames_.at(index), count));
    }
}

void ReplicaRow::clearPixelStatistics()
{
    latestStatistics_.reset();
    cachedPixelCounts_.clear();
    refreshStatisticsLabels();
    emit pixelCountsChanged();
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
