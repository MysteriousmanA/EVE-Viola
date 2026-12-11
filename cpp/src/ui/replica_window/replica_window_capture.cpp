#include "ui/replica_window.h"

#include <QLabel>
#include <QTimer>

void ReplicaWindow::initializeRegionCapture()
{
    services_.frames.subscribe(replicaId_, this,
        [this](quint64 request, const QImage& frame) {
            if (regionCapture_.takeFrameRequest(request)) {
                acceptFrozenFrame(frame);
            }
        },
        [this](quint64 request, const QString& error) {
            if (regionCapture_.takeFrameRequest(request)) {
                showFailure(QStringLiteral("无法冻结画面"), NativeException(error, -4));
            }
        });
}

bool ReplicaWindow::isCapturingRegion() const noexcept
{
    return regionCapture_.selecting();
}

const std::optional<QRect>& ReplicaWindow::selectedRegion() const noexcept
{
    return regionCapture_.selectedRegion();
}

const std::optional<QRect>& ReplicaWindow::capturedRegion() const noexcept
{
    return capturedRegion_;
}

QString ReplicaWindow::regionDescription() const noexcept
{
    if (!capturedRegion_.has_value()) {
        return QStringLiteral("未截取");
    }
    const auto& region = *capturedRegion_;
    return QStringLiteral("%1×%2 @ (%3,%4)")
        .arg(region.width())
        .arg(region.height())
        .arg(region.left())
        .arg(region.top());
}

QRect ReplicaWindow::displaySourceRegion() const noexcept
{
    if (source_ && sourceSize_.isEmpty()) { return {}; }
    if (!capturedRegion_) { return QRect(QPoint{}, sourceSize_); }
    return expandedDisplayRegion(*capturedRegion_, displayMargins_, source_ ? sourceSize_ : QSize{});
}

void ReplicaWindow::setDisplayMargins(const QMargins& margins)
{
    if (displayMargins_ == margins) { return; }
    displayMargins_ = margins;
    if (!capturedRegion_) { return; }
    // A visual edit must not invalidate samples, restart timers or reset rule state.
    sourceSize_ = sourceFrameSize();
    applyContentAspectRatio();
    updateThumbnail();
}

void ReplicaWindow::beginRegionCapture()
{
    if (!thumbnail_ || !source_ || displaySourceRegion().isEmpty()
        || isCapturingRegion() || regionCapture_.waitingForFrame()) {
        return;
    }
    colorLogicEngine_.resetNotificationObservation();
    emptyLabel_->hide();
    const auto request = services_.frames.request(
        replicaId_, static_cast<std::uintptr_t>(winId()));
    regionCapture_.setFrameRequest(request);
    if (request == 0) {
        showFailure(QStringLiteral("无法冻结画面"), NativeException(QStringLiteral("捕获服务不可用"), -4));
    }
}

void ReplicaWindow::acceptFrozenFrame(const QImage& frame)
{
    if (!source_ || !thumbnail_ || closedNotified_) { return; }
    if (frame.isNull()) {
        showFailure(QStringLiteral("无法冻结画面"), NativeException(QStringLiteral("捕获窗口画面"), -4));
        return;
    }

    regionCapture_.startSelection(frame);
    updateThumbnail();
    update();
}

void ReplicaWindow::cancelRegionCapture()
{
    regionCapture_.cancelFrameRequest();
    services_.frames.cancel(replicaId_);
    finishRegionCapture(false);
}

void ReplicaWindow::setRegionPresets(const QList<RegionPreset>& presets)
{
    regionPresets_ = presets;
}

void ReplicaWindow::applyRegionPreset(const RegionPreset& preset)
{
    if (regionCapture_.waitingForFrame()) { cancelRegionCapture(); }
    if (!source_.has_value()) {
        if (!preset.region.isValid() || preset.region.isEmpty()) { return; }
        capturedRegion_ = preset.region;
        displayMargins_ = preset.displayMargins;
        emit regionCaptured(preset.region);
        emit regionPresetApplied(preset.id, preset.name);
        emit displaySourceSizeChanged(displaySourceRegion().size());
        emit regionCaptureChanged(regionDescription());
        setStatisticsInterval(preset.statisticsIntervalMs);
        emit settingsChanged();
        return;
    }
    if (!thumbnail_ || preset.region.isEmpty()) { return; }
    sourceSize_ = sourceFrameSize();
    colorLogicEngine_.resetNotificationObservation();
    capturedRegion_ = preset.region;
    displayMargins_ = preset.displayMargins;
    regionCapture_.clearSelection();
    applyContentAspectRatio();
    updateThumbnail();
    emit regionCaptured(preset.region);
    emit regionPresetApplied(preset.id, preset.name);
    emit regionCaptureChanged(regionDescription());
    emit pixelStatisticsUnavailable();
    setStatisticsInterval(preset.statisticsIntervalMs);
    syncStatisticsRegistration();
}

void ReplicaWindow::setCapturedRegion(const QRect& region)
{
    if (regionCapture_.waitingForFrame()) { cancelRegionCapture(); }
    if (!source_.has_value() && region.isValid() && !region.isEmpty()) {
        capturedRegion_ = region;
        displayMargins_ = {};
        emit regionCaptured(region);
        emit displaySourceSizeChanged(region.size());
        emit regionCaptureChanged(regionDescription());
        emit settingsChanged();
        return;
    }
    if (!thumbnail_.has_value() || !source_.has_value() || region.isEmpty()) {
        return;
    }
    try {
        sourceSize_ = thumbnail_->sourceSize();
    } catch (const NativeException&) {
        return;
    }
    colorLogicEngine_.resetNotificationObservation();
    capturedRegion_ = region;
    displayMargins_ = {};
    regionCapture_.clearSelection();
    applyContentAspectRatio();
    updateThumbnail();
    emit regionCaptured(region);
    emit regionCaptureChanged(regionDescription());
    emit pixelStatisticsUnavailable();
    syncStatisticsRegistration();
}

void ReplicaWindow::finishRegionCapture(bool confirmed)
{
    if (!isCapturingRegion()) {
        return;
    }
    const auto region = selectedRegion();
    regionCapture_.endSelection();

    if (confirmed && region.has_value() && !region->isEmpty()) {
        const auto sourceRegion = mapToSource(*region);
        if (sourceRegion.has_value()) {
            colorLogicEngine_.resetNotificationObservation();
            capturedRegion_ = sourceRegion;
            displayMargins_ = {};
            applyContentAspectRatio();
            emit regionCaptured(*sourceRegion);
            emit regionCaptureChanged(regionDescription());
            emit pixelStatisticsUnavailable();
            syncStatisticsRegistration();
        }
    }
    resumeFromCapture();
}

void ReplicaWindow::resumeFromCapture()
{
    regionCapture_.clearSelection();
    if (!thumbnail_.has_value() || !source_.has_value()) {
        emptyLabel_->show();
        return;
    }
    sourceCheckTimer_->start();
    updateThumbnail();
    update();
}

std::optional<QRect> ReplicaWindow::mapToSource(
    const QRect& windowRegion) const
{
    if (sourceSize_.width() <= 0 || sourceSize_.height() <= 0) {
        return std::nullopt;
    }
    const QRect displaySource = displaySourceRegion();
    const auto fitted = displayRect();
    if (fitted.width() <= 0 || fitted.height() <= 0) {
        return std::nullopt;
    }
    const auto scaleX =
        static_cast<double>(displaySource.width()) / fitted.width();
    const auto scaleY =
        static_cast<double>(displaySource.height()) / fitted.height();
    const auto left = displaySource.left()
        + qRound((windowRegion.left() - fitted.left()) * scaleX);
    const auto top = displaySource.top()
        + qRound((windowRegion.top() - fitted.top()) * scaleY);
    const auto right = displaySource.left()
        + qRound((windowRegion.right() - fitted.left()) * scaleX);
    const auto bottom = displaySource.top()
        + qRound((windowRegion.bottom() - fitted.top()) * scaleY);
    const auto clipped = QRect(left, top, right - left + 1, bottom - top + 1).intersected(displaySource);
    if (clipped.isEmpty()) { return std::nullopt; }
    return clipped;
}
