#include "ui/replica_window.h"
#include "app/activation_coordinator.h"

#include <utility>
#include <QLabel>
#include <QScopedValueRollback>
#include <QShowEvent>
#include <QTimer>

#include "runtime/runtime_logger.h"

using SourcePresence = ReplicaThumbnailRecovery::SourcePresence;

void ReplicaWindow::initializeSourceMonitoring()
{
    sourceCheckTimer_ = new QTimer(this);
    sourceCheckTimer_->setInterval(ReplicaThumbnailRecovery::kRetryIntervalMs);
    connect(sourceCheckTimer_, &QTimer::timeout, this, [this] {
        // DWM can keep accepting updates for a dead source. Check independently
        // of thumbnail errors, visibility, capture and popup presentation.
        if (source_ && sourcePresence(source_->hwnd) == SourcePresence::Missing) {
            closeUnavailableSource(source_->title);
            return;
        }
        renewThumbnail();
    });
}

SourcePresence ReplicaWindow::sourcePresence(std::uintptr_t hwnd) const
{
    try {
        return services_.sources.isPresent(hwnd) ? SourcePresence::Present : SourcePresence::Missing;
    } catch (const NativeException&) {
        return SourcePresence::Unknown;
    }
}

void ReplicaWindow::closeUnavailableSource(const QString& title)
{
    if (sourceClosing_ || closedNotified_) { return; }
    // A disappearing candidate must not close a pre-existing window while a
    // shortcut is still being prepared. The caller will restore its prior state.
    if (provisionalSource_) {
        sourceCheckTimer_->stop();
        thumbnail_.reset();
        source_.reset();
        return;
    }
    const QString unavailableTitle = title;
    // Notifications synchronously refresh bindings and can contain stale HWNDs.
    // Seal this instance before any callback can bind or show it again.
    sourceClosing_ = true;
    colorLogicEngine_.resetNotificationObservation();
    thumbnail_.reset();
    source_.reset();
    sourceCheckTimer_->stop();
    activation_.cancelAutomaticActivation(replicaId_);
    services_.statistics.remove(replicaId_);
    emit pixelStatisticsUnavailable();
    emit sourceUnavailable(unavailableTitle);
    close();
}

void ReplicaWindow::renewThumbnail()
{
    if (!thumbnail_ || !source_ || !isVisible() || isMinimized()
        || isCapturingRegion() || regionCapture_.waitingForFrame() || closedNotified_) {
        updateThumbnail();
        return;
    }
    try {
        services_.sources.resumeThumbnailSource(source_->hwnd);
        try {
            const QSize size = thumbnail_->sourceSize();
            if (sourceSize_ != size) {
                sourceSize_ = size;
                applyContentAspectRatio();
            }
            updateThumbnail();
        } catch (const NativeException&) {
            thumbnailRecovery_.requestRenewal();
        }
        if (!source_ || sourceClosing_ || closedNotified_) { return; }
        if (!thumbnailRecovery_.tryBeginRenewal()) { return; }
        auto replacement = services_.sources.createThumbnail(
            static_cast<std::uintptr_t>(winId()), source_->hwnd);
        const QSize size = replacement.sourceSize();
        if (sourceSize_ != size) {
            sourceSize_ = size;
            applyContentAspectRatio();
        }
        // Fully configure the new relationship before releasing the old one,
        // so a failed renewal keeps the existing picture and source settings.
        configureThumbnail(replacement);
        thumbnail_ = std::move(replacement);
        thumbnailRecovery_.renewalSucceeded();
        update();
    } catch (const NativeException& error) {
        RuntimeLogger::writeEvent(QStringLiteral("thumbnail_renewal_failed"), QJsonObject{
            {QStringLiteral("replica_id"), static_cast<double>(replicaId_)},
            {QStringLiteral("source_hwnd"), RuntimeLogger::formatWindowHandle(source_->hwnd)},
            {QStringLiteral("operation"), error.operation()},
            {QStringLiteral("status"), error.status()},
        });
        // Retain the established source-loss/popup behavior if the old
        // relationship also fails. A transient renewal failure alone is safe.
        updateThumbnail();
    }
}

const std::optional<WindowInfo>& ReplicaWindow::source() const noexcept
{
    return source_;
}

QSize ReplicaWindow::sourceFrameSize() const
{
    if (thumbnail_.has_value()) {
        try {
            return thumbnail_->sourceSize();
        } catch (const NativeException&) {
        }
    }
    return sourceSize_;
}

void ReplicaWindow::selectSource(const WindowInfo& source)
{
    selectSourceImpl(source, true);
}

void ReplicaWindow::selectSourceFull(const WindowInfo& source)
{
    selectSourceImpl(source, false);
}

void ReplicaWindow::selectBindingSource(const WindowInfo& source, const QRect& region, bool provisional)
{
    const QScopedValueRollback guard(provisionalSource_, provisional);
    selectSource(source);
    if (region.isValid()) { setCapturedRegion(region); }
}

std::optional<ReplicaWindow::UnboundSourceState> ReplicaWindow::unboundSourceState() const
{
    if (source_) { return std::nullopt; }
    return UnboundSourceState{capturedRegion_, displayMargins_, sourceSize_, contentAspectRatio_,
                              emptyLabel_->text(), emptyLabel_->isHidden()};
}

void ReplicaWindow::restoreUnboundSource(const UnboundSourceState& state)
{
    if (unboundSourceState() == state) { return; }
    // Undo a provisional selection without trying to register a null HWND.
    sourceCheckTimer_->stop();
    activation_.cancelAutomaticActivation(replicaId_);
    services_.statistics.remove(replicaId_);
    thumbnail_.reset();
    source_.reset();
    thumbnailRecovery_.reset();
    sourceSize_ = state.sourceSize;
    capturedRegion_ = state.region;
    displayMargins_ = state.margins;
    // An unbound window may have saved coordinates but no aspect constraint.
    // Restore the constraint before resizeEvent sees the original geometry.
    contentAspectRatio_ = state.aspectRatio;
    updateMinimumSize();
    emptyLabel_->setText(state.message);
    emptyLabel_->setHidden(state.messageHidden);
    update();
    emit pixelStatisticsUnavailable();
    emit sourceTitleChanged({});
    emit regionCaptured(capturedRegion_.value_or(QRect{}));
    emit displaySourceSizeChanged(capturedRegion_ ? displaySourceRegion().size() : QSize{});
    emit regionCaptureChanged(regionDescription());
}

void ReplicaWindow::selectSourceImpl(const WindowInfo& source, bool preserveRegion)
{
    if (sourceClosing_ || closedNotified_) { return; }
    colorLogicEngine_.resetNotificationObservation();
    cancelRegionCapture();
    activation_.cancelAutomaticActivation(replicaId_);
    services_.statistics.remove(replicaId_);
    emit pixelStatisticsUnavailable();
    thumbnail_.reset();
    source_.reset();
    thumbnailRecovery_.reset();
    if (!preserveRegion) {
        capturedRegion_.reset();
        displayMargins_ = {};
    }
    try {
        auto thumbnail = services_.sources.createThumbnail(
            static_cast<std::uintptr_t>(winId()),
            source.hwnd);
        const auto sourceSize = thumbnail.sourceSize();
        thumbnail_.emplace(std::move(thumbnail));
        sourceSize_ = sourceSize;
        source_ = source;
        emptyLabel_->hide();
        emit sourceTitleChanged(source.title);
        emit regionCaptureChanged(regionDescription());
        applyContentAspectRatio();
        updateThumbnail();
        if (!source_ || sourceClosing_ || closedNotified_) { return; }
        sourceCheckTimer_->start();
        syncStatisticsRegistration();
    } catch (const NativeException& error) {
        RuntimeLogger::writeEvent(QStringLiteral("replica_source_bind_failed"), QJsonObject{
            {QStringLiteral("replica_id"), static_cast<double>(replicaId_)},
            {QStringLiteral("source_hwnd"), RuntimeLogger::formatWindowHandle(source.hwnd)},
            {QStringLiteral("source_title"), source.title},
            {QStringLiteral("operation"), error.operation()},
            {QStringLiteral("status"), error.status()},
        });
        thumbnail_.reset();
        source_.reset();
        activation_.cancelAutomaticActivation(replicaId_);
        sourceCheckTimer_->stop();
        services_.statistics.remove(replicaId_);
        if (source.hwnd != 0 && sourcePresence(source.hwnd) == SourcePresence::Missing) {
            closeUnavailableSource(source.title);
            return;
        }
        emit pixelStatisticsUnavailable();
        showFailure(QStringLiteral("无法显示窗口"), error);
    }
}

void ReplicaWindow::configureThumbnail(const ThumbnailHandle& thumbnail) const
{
    const QRect source = displaySourceRegion();
    const QRect destination = thumbnailDestinationRect();
    if (source.isEmpty() || destination.isEmpty()) {
        // DWM treats an omitted source rectangle as the whole window. Hide the
        // relationship with a valid destination until the requested area returns.
        const QRect pixel(0, 0, 1, 1);
        thumbnail.update(pixel, pixel, 255, false);
        return;
    }
    // The frozen selection frame is painted underneath the live DWM surface.
    thumbnail.update(source, destination, 255, !isCapturingRegion());
}

void ReplicaWindow::updateThumbnail()
{
    if (!thumbnail_.has_value()) {
        return;
    }
    try {
        configureThumbnail(*thumbnail_);
    } catch (const NativeException& error) {
        const auto presence = source_ ? sourcePresence(source_->hwnd) : SourcePresence::Missing;
        if (thumbnailRecovery_.recoverFromUpdateFailure(presence)) {
            if (!popupRevealed_) {
                RuntimeLogger::writeEvent(QStringLiteral("thumbnail_update_retry"), QJsonObject{
                    {QStringLiteral("replica_id"), static_cast<double>(replicaId_)},
                    {QStringLiteral("source_hwnd"), RuntimeLogger::formatWindowHandle(source_->hwnd)},
                    {QStringLiteral("operation"), error.operation()},
                    {QStringLiteral("status"), error.status()},
                });
            }
            return;
        }
        const QString unavailableTitle = source_.has_value() ? source_->title : QString{};
        closeUnavailableSource(unavailableTitle);
    }
}

void ReplicaWindow::showFailure(
    const QString& heading,
    const NativeException& error)
{
    emptyLabel_->setText(
        QStringLiteral("%1\n%2").arg(heading, QString::fromUtf8(error.what())));
    emptyLabel_->show();
}

void ReplicaWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    renewThumbnail();
}
