#include "ui/replica_window.h"

#include <utility>
#include <QLabel>
#include <QShowEvent>
#include <QTimer>

#include "runtime/runtime_logger.h"

void ReplicaWindow::initializeSourceMonitoring()
{
    sourceCheckTimer_ = new QTimer(this);
    sourceCheckTimer_->setInterval(kSourceCheckIntervalMs);
    connect(sourceCheckTimer_, &QTimer::timeout, this, [this] {
        // DWM can keep accepting updates for a dead source. Check independently
        // of thumbnail errors, visibility, capture and popup presentation.
        if (source_ && !sourceWindowPresent(source_->hwnd)) {
            closeUnavailableSource(source_->title);
            return;
        }
        renewThumbnail();
    });
}

bool ReplicaWindow::sourceWindowPresent(std::uintptr_t hwnd) const
{
    try {
        for (const auto& candidate : gateway_.listEveWindows()) {
            if (candidate.hwnd == hwnd) { return true; }
        }
        return false;
    } catch (const NativeException&) {
        // Failed enumeration is not evidence that the source has exited.
        return true;
    }
}

void ReplicaWindow::closeUnavailableSource(const QString& title)
{
    if (sourceClosing_ || closedNotified_) { return; }
    const QString unavailableTitle = title;
    // Notifications synchronously refresh bindings and can contain stale HWNDs.
    // Seal this instance before any callback can bind or show it again.
    sourceClosing_ = true;
    colorLogicEngine_.resetNotificationObservation();
    thumbnail_.reset();
    source_.reset();
    sourceCheckTimer_->stop();
    gateway_.cancelAutomaticActivation(replicaId_);
    statisticsCoordinator_.remove(replicaId_);
    emit pixelStatisticsUnavailable();
    emit sourceUnavailable(unavailableTitle);
    close();
}

void ReplicaWindow::renewThumbnail()
{
    if (!thumbnail_ || !source_ || !isVisible() || isMinimized()
        || capturingRegion_ || frameCapturePending_ || closedNotified_) {
        updateThumbnail();
        return;
    }
    try {
        gateway_.resumeThumbnailSource(source_->hwnd);
        try {
            const QSize size = thumbnail_->sourceSize();
            if (!size.isValid() || size.isEmpty()) {
                throw NativeException(QStringLiteral("读取源窗口尺寸"), -4);
            }
            if (sourceSize_ != size) {
                sourceSize_ = size;
                applyContentAspectRatio();
            }
            updateThumbnail();
        } catch (const NativeException&) {
            thumbnailRecoveryPending_ = true;
        }
        if (!source_ || sourceClosing_ || closedNotified_) { return; }
        // DWM normally updates the existing relationship itself. Retain only a
        // slow safety renewal for silent stale surfaces (no progress API exists).
        if ((!thumbnailRecoveryPending_ && !thumbnailSafetyDeadline_.hasExpired())
            || !thumbnailRetryDeadline_.hasExpired()) { return; }
        thumbnailRetryDeadline_.setRemainingTime(kSourceCheckIntervalMs);
        auto replacement = gateway_.createThumbnail(
            static_cast<std::uintptr_t>(winId()), source_->hwnd);
        const QSize size = replacement.sourceSize();
        if (!size.isValid() || size.isEmpty()) {
            throw NativeException(QStringLiteral("读取源窗口尺寸"), -4);
        }
        const QRect source = capturedRegion_.value_or(QRect(QPoint{}, size));
        // Fully configure the new relationship before releasing the old one,
        // so a failed renewal keeps the existing picture and source settings.
        replacement.update(source, thumbnailDestinationRect(), 255, true);
        thumbnail_ = std::move(replacement);
        thumbnailRecoveryPending_ = false;
        thumbnailSafetyDeadline_.setRemainingTime(kThumbnailSafetyRenewalMs);
        if (sourceSize_ != size) {
            sourceSize_ = size;
            applyContentAspectRatio();
        }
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
            const QSize currentSize = thumbnail_->sourceSize();
            if (currentSize.isValid() && !currentSize.isEmpty()) {
                return currentSize;
            }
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

void ReplicaWindow::selectSourceImpl(const WindowInfo& source, bool preserveRegion)
{
    if (sourceClosing_ || closedNotified_) { return; }
    colorLogicEngine_.resetNotificationObservation();
    cancelRegionCapture();
    gateway_.cancelAutomaticActivation(replicaId_);
    statisticsCoordinator_.remove(replicaId_);
    emit pixelStatisticsUnavailable();
    thumbnail_.reset();
    source_.reset();
    thumbnailRecoveryPending_ = false;
    thumbnailRetryDeadline_.setRemainingTime(0);
    thumbnailSafetyDeadline_.setRemainingTime(kThumbnailSafetyRenewalMs);
    selectedRegion_.reset();
    const auto previousRegion = preserveRegion
        ? capturedRegion_
        : std::optional<QRect>{};
    capturedRegion_.reset();
    try {
        auto thumbnail = gateway_.createThumbnail(
            static_cast<std::uintptr_t>(winId()),
            source.hwnd);
        const auto sourceSize = thumbnail.sourceSize();
        thumbnail_.emplace(std::move(thumbnail));
        sourceSize_ = sourceSize;
        source_ = source;
        emptyLabel_->hide();
        bool regionDiscarded = false;
        if (previousRegion.has_value()) {
            const QRect bounds(0, 0, sourceSize_.width(), sourceSize_.height());
            const QRect applied = previousRegion->normalized().intersected(bounds);
            if (!applied.isEmpty()) {
                capturedRegion_ = applied;
            } else {
                regionDiscarded = true;
            }
        }
        emit sourceTitleChanged(source.title);
        emit regionCaptureChanged(regionDiscarded
            ? QStringLiteral("未发现区域，已重置")
            : regionDescription());
        applyContentAspectRatio();
        updateThumbnail();
        if (sourceClosing_ || closedNotified_) { return; }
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
        gateway_.cancelAutomaticActivation(replicaId_);
        sourceCheckTimer_->stop();
        statisticsCoordinator_.remove(replicaId_);
        if (source.hwnd != 0 && !sourceWindowPresent(source.hwnd)) {
            closeUnavailableSource(source.title);
            return;
        }
        emit pixelStatisticsUnavailable();
        showFailure(QStringLiteral("无法显示窗口"), error);
    }
}

void ReplicaWindow::updateThumbnail()
{
    if (!thumbnail_.has_value()) {
        return;
    }
    const QRect source = capturedRegion_.value_or(
        QRect(0, 0, sourceSize_.width(), sourceSize_.height()));
    const QRect destination = thumbnailDestinationRect();
    try {
        // DWM thumbnails are composed above the QWidget backing store. Once a
        // capture starts, showing the live thumbnail again would cover the
        // frozen QImage and make the selection appear to resume playing.
        const bool visible = !capturingRegion_;
        thumbnail_->update(source, destination, 255, visible);
    } catch (const NativeException& error) {
        thumbnailRecoveryPending_ = true;
        if (popupRevealed_ && source_ && sourceWindowPresent(source_->hwnd)) {
            return;
        }
        // A DWM relationship can fail while the game window is still alive.
        // Keep the source and let the monitoring timer renew the relationship;
        // closing here would turn a transient preview failure into a lost window.
        if (source_) {
            const bool sourcePresent = sourceWindowPresent(source_->hwnd);
            if (sourcePresent) {
                RuntimeLogger::writeEvent(QStringLiteral("thumbnail_update_retry"), QJsonObject{
                    {QStringLiteral("replica_id"), static_cast<double>(replicaId_)},
                    {QStringLiteral("source_hwnd"), RuntimeLogger::formatWindowHandle(source_->hwnd)},
                    {QStringLiteral("operation"), error.operation()},
                    {QStringLiteral("status"), error.status()},
                });
                return;
            }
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
