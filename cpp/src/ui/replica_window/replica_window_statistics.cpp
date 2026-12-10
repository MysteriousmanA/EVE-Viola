#include "ui/replica_window.h"

#include "config/config_validation.h"

void ReplicaWindow::initializeStatistics()
{
    services_.statistics.subscribe(replicaId_, this,
        [this](const std::optional<PixelStatistics>& result) {
            if (!result) {
                emit pixelStatisticsUnavailable();
                return;
            }
            const auto& statistics = *result;
            lastStatistics_ = statistics;
            lastRedCount_ = statistics.redCount;
            lastWhiteCount_ = statistics.whiteCount;
            emit pixelStatisticsChanged(statistics.redCount, statistics.whiteCount);
            emit colorStatisticsChanged(statistics);
            evaluateColorLogic(statistics);
        });
}

int ReplicaWindow::statisticsIntervalMs() const noexcept
{
    return statisticsIntervalMs_;
}

void ReplicaWindow::setStatisticsInterval(int milliseconds)
{
    if (!isValidStatisticsIntervalMs(milliseconds)) {
        return;
    }
    const bool changed = statisticsIntervalMs_ != milliseconds;
    const bool enabled = milliseconds != kStatisticsIntervalDisabledMs;
    const bool wasEnabled = statisticsIntervalMs_ != kStatisticsIntervalDisabledMs;
    statisticsIntervalMs_ = milliseconds;
    if (!enabled) { colorLogicEngine_.resetNotificationObservation(); }
    if (wasEnabled && !enabled) {
        emit pixelStatisticsUnavailable();
    }
    syncStatisticsRegistration();
    if (changed) {
        emit statisticsIntervalChanged(milliseconds);
    }
}

void ReplicaWindow::syncStatisticsRegistration()
{
    // Shared rules pause through their required colors. Standalone windows
    // own their registration and must also discard work from before a pause.
    if (!globalColorLogicManaged_ && !desktopPetMode_.monitorsRules()) {
        services_.statistics.remove(replicaId_);
        return;
    }
    const auto request = planReplicaSampling(
        source_ ? std::optional{source_->hwnd} : std::nullopt,
        capturedRegion_, statisticsIntervalMs_, globalColorLogicManaged_, statisticsColors_,
        logicRequiredColors_, appliedColorRules_, {colorLogicSlotRule(1), colorLogicSlotRule(2)});
    if (request) {
        services_.statistics.update(replicaId_, *request);
    } else {
        services_.statistics.remove(replicaId_);
    }
}

void ReplicaWindow::setStatisticsColors(const QList<PixelColorTarget>& colors)
{
    const auto normalized = normalizedPixelColorTargets(colors);
    if (normalized == statisticsColors_) { return; }
    statisticsColors_ = normalized;
    emit pixelStatisticsUnavailable();
    syncStatisticsRegistration();
    emit settingsChanged();
}
