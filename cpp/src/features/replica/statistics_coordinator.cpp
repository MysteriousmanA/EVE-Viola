#include "features/replica/statistics_coordinator.h"
#include "config/config_types.h"
#include "features/replica_list/statistics_workload_estimator.h"
#include "runtime/performance_recorder.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <utility>

#include <QElapsedTimer>
#include <QMetaObject>
#include <QPointer>
#include <QTimer>
#include <QtConcurrentRun>

namespace {

constexpr int kMaximumCaptureConcurrency = 2;
constexpr int kMinimumSourceCaptureIntervalMs = kStatisticsIntervalMinimumMs;

struct BatchOutcome {
    StatisticsCaptureBatch capture;
    bool failed{};
};

qint64 alignedStatisticsPeriod(int intervalMs, int baseIntervalMs)
{
    // Round up so alignment never increases the configured sample frequency.
    return ((static_cast<qint64>(intervalMs) + baseIntervalMs - 1) / baseIntervalMs)
        * baseIntervalMs;
}

} // namespace

StatisticsCoordinator::StatisticsCoordinator(
    PlannedStatisticsCapture capture, std::function<QImage(std::uintptr_t)> frameCapture,
    QObject* parent)
    : QObject(parent)
    , plannedCapture_(std::move(capture))
    , frameCapture_(std::move(frameCapture))
{
    auto elapsed = std::make_shared<QElapsedTimer>();
    elapsed->start();
    clock_ = [elapsed] { return elapsed->elapsed(); };
    ownsExecutor_ = true;
    threadPool_.setMaxThreadCount(kMaximumCaptureConcurrency);
    // PrintWindow previews must still work while both sampling workers wait inside WGC.
    previewPool_.setMaxThreadCount(1);
    previewPool_.setExpiryTimeout(1000);
    executor_ = [this](std::function<void()> task) {
        static_cast<void>(QtConcurrent::run(
            &threadPool_,
            [task = std::move(task)]() mutable { task(); }));
    };
    initialize();
}

StatisticsCoordinator::StatisticsCoordinator(
    StatisticsClock clock,
    StatisticsCapture capture,
    StatisticsExecutor executor,
    QObject* parent)
    : StatisticsCoordinator(std::move(clock), std::move(capture), std::move(executor), {}, parent)
{
}

StatisticsCoordinator::StatisticsCoordinator(
    StatisticsClock clock, StatisticsCapture capture, StatisticsExecutor executor,
    std::function<QImage(std::uintptr_t)> frameCapture, QObject* parent)
    : QObject(parent)
    , clock_(std::move(clock))
    , capture_([capture = std::move(capture)](std::uintptr_t hwnd,
          const QList<std::optional<QRect>>& regions, const QList<PixelColorTarget>&) {
          return capture(hwnd, regions);
      })
    , executor_(std::move(executor))
    , frameCapture_(std::move(frameCapture))
{
    initialize();
}

StatisticsCoordinator::StatisticsCoordinator(
    StatisticsClock clock, ColorStatisticsCapture capture, StatisticsExecutor executor,
    QObject* parent)
    : QObject(parent), clock_(std::move(clock)), capture_(std::move(capture)),
      executor_(std::move(executor))
{
    initialize();
}

StatisticsCoordinator::~StatisticsCoordinator()
{
    stop();
    // MainWindow waits asynchronously for idle before destruction. Keep this
    // final ownership barrier for callers that destroy the service directly.
    if (ownsExecutor_) {
        previewPool_.waitForDone();
        threadPool_.waitForDone();
    }
}

StatisticsCoordinator::StatisticsCoordinator(
    StatisticsClock clock, PlannedStatisticsCapture capture, StatisticsExecutor executor,
    QObject* parent)
    : QObject(parent)
    , clock_(std::move(clock))
    , plannedCapture_(std::move(capture))
    , executor_(std::move(executor))
{
    initialize();
}

void StatisticsCoordinator::setResultHandler(
    ReplicaId id, QObject* owner, StatisticsResultHandler handler)
{
    resultRecipients_.setHandler(id, owner, std::move(handler));
}

void StatisticsCoordinator::initialize()
{
    setObjectName(QStringLiteral("statisticsCoordinator"));
    timer_ = new QTimer(this);
    timer_->setSingleShot(true);
    // A single deadline, including long intervals. Early coarse wakeups would
    // only scan the registrations and arm another timer for the same deadline.
    timer_->setTimerType(Qt::PreciseTimer);
    connect(timer_, &QTimer::timeout, this, &StatisticsCoordinator::processDue);
    start();
}

void StatisticsCoordinator::upsert(
    ReplicaId id,
    std::uintptr_t hwnd,
    std::optional<QRect> region,
    int intervalMs,
    const QList<PixelColorTarget>& targets)
{
    if (id == 0 || hwnd == 0 || intervalMs <= 0) {
        remove(id);
        return;
    }

    intervalMs = std::max(intervalMs, kMinimumSourceCaptureIntervalMs);

    const auto normalizedTargets = normalizedPixelColorTargets(targets);
    const auto existing = registrations_.constFind(id);
    if (existing != registrations_.cend()
        && existing->hwnd == hwnd
        && existing->region == region
        && existing->intervalMs == intervalMs
        && existing->targets == normalizedTargets) {
        return;
    }

    const auto nowMs = clock_();
    if (!scheduleOriginMs_) { scheduleOriginMs_ = nowMs; }
    // Keep an already due sample eligible when its region/targets are edited
    // just before dispatch. The new version still invalidates any old result.
    const bool added = existing == registrations_.cend();
    const bool sameSchedule = !added
        && existing->hwnd == hwnd && existing->intervalMs == intervalMs;
    const auto earliestMs = sameSchedule ? existing->nextDueMs
        : (phasesCommitted_ ? nowMs : *scheduleOriginMs_);
    registrations_.insert(id, Registration{
        id,
        hwnd,
        std::move(region),
        intervalMs,
        nextVersion_++,
        earliestMs,
        false,
        normalizedTargets,
    });
    scheduleRephase();
    if (running_ && added) { emit samplingChanged(id, true); }
}

void StatisticsCoordinator::remove(ReplicaId id)
{
    if (registrations_.remove(id)) {
        scheduleRephase();
        if (running_) { emit samplingChanged(id, false); }
    }
}

void StatisticsCoordinator::start()
{
    if (running_) {
        return;
    }
    running_ = true;
    scheduleRephase();
    for (const auto id : registrations_.keys()) { emit samplingChanged(id, true); }
}

void StatisticsCoordinator::stop()
{
    if (!running_ && !ownsExecutor_) {
        return;
    }
    const auto activeIds = running_ ? registrations_.keys() : QList<ReplicaId>{};
    running_ = false;
    if (timer_ != nullptr) {
        timer_->stop();
    }
    registrations_.clear();
    capturedFrameSizes_.clear();
    scheduleOriginMs_.reset();
    sourcePhasesMs_.clear();
    phasesCommitted_ = false;
    rephasePending_ = false;
    const auto preview = frameRequests_.value(previewRecipient);
    pendingPreviewSource_ = 0;
    frameRequests_.clear();
    if (preview) { emit frameUnavailable(previewRecipient, preview, QStringLiteral("截图服务已停止")); }
    for (const auto id : activeIds) { emit samplingChanged(id, false); }
    if (!activeIds.isEmpty()) { emit workloadChanged(0); }
}

bool StatisticsCoordinator::isIdle() const noexcept
{
    return diagnostics_.activeBatches == 0 && activeFrameCaptures_ == 0 && !previewInFlight_;
}

void StatisticsCoordinator::cancelFrame(ReplicaId id)
{
    if (id == previewRecipient) { pendingPreviewSource_ = 0; }
    frameRequests_.remove(id);
}

quint64 StatisticsCoordinator::requestPreviewFrame(std::uintptr_t hwnd)
{
    if (!running_ || !frameCapture_ || !hwnd || frameRequests_.contains(previewRecipient)) {
        return 0;
    }
    const auto request = nextFrameRequest_++;
    frameRequests_.insert(previewRecipient, request);
    pendingPreviewSource_ = hwnd;
    dispatchPendingPreview();
    return request;
}

void StatisticsCoordinator::cancelPreviewFrame(quint64 request)
{
    if (request && frameRequests_.value(previewRecipient) == request) {
        cancelFrame(previewRecipient);
    }
}

void StatisticsCoordinator::dispatchPendingPreview()
{
    if (!pendingPreviewSource_ || previewInFlight_) { return; }
    previewInFlight_ = true;
    const auto hwnd = std::exchange(pendingPreviewSource_, 0);
    dispatchFrame(previewRecipient, hwnd, frameRequests_.value(previewRecipient));
}

bool StatisticsCoordinator::sourceBusy(std::uintptr_t hwnd) const
{
    return inFlightSources_.contains(hwnd)
        || std::find(inFlightFrames_.cbegin(), inFlightFrames_.cend(), hwnd) != inFlightFrames_.cend();
}

quint64 StatisticsCoordinator::requestFrame(ReplicaId id, std::uintptr_t hwnd)
{
    if (!running_ || !frameCapture_ || id == 0 || id == previewRecipient || hwnd == 0
        || activeFrameCaptures_ >= kMaximumCaptureConcurrency
        || inFlightFrames_.contains(id) || sourceBusy(hwnd)) { return 0; }
    const auto request = nextFrameRequest_++;
    frameRequests_.insert(id, request);
    inFlightFrames_.insert(id, hwnd);
    ++activeFrameCaptures_;
    armTimer();
    dispatchFrame(id, hwnd, request);
    return request;
}

void StatisticsCoordinator::dispatchFrame(ReplicaId id, std::uintptr_t hwnd, quint64 request)
{
    const auto capture = frameCapture_;
    const QPointer<StatisticsCoordinator> guard(this);
    auto task = [capture, guard, id, hwnd, request] {
        QImage image;
        QString error;
        try { image = capture(hwnd); }
        catch (const std::exception& failure) { error = QString::fromUtf8(failure.what()); }
        catch (...) { error = QStringLiteral("Unknown capture failure"); }
        if (!guard) { return; }
        QMetaObject::invokeMethod(guard, [guard, id, request, image = std::move(image), error] {
            if (!guard) { return; }
            if (id == previewRecipient) {
                guard->previewInFlight_ = false;
                guard->dispatchPendingPreview();
            } else {
                --guard->activeFrameCaptures_;
                guard->inFlightFrames_.remove(id);
            }
            if (guard->running_ && guard->frameRequests_.value(id) == request) {
                guard->frameRequests_.remove(id);
                if (error.isEmpty() && !image.isNull()) { emit guard->frameReady(id, request, image); }
                else { emit guard->frameUnavailable(id, request, error); }
            }
            if (id != previewRecipient) { guard->armTimer(); }
            if (guard->isIdle()) { emit guard->idle(); }
        }, Qt::QueuedConnection);
    };
    if (id == previewRecipient && ownsExecutor_) {
        static_cast<void>(QtConcurrent::run(&previewPool_, std::move(task)));
    } else {
        executor_(std::move(task));
    }
}

StatisticsDiagnostics StatisticsCoordinator::diagnostics() const noexcept
{
    return diagnostics_;
}

StatisticsWorkloadEstimate StatisticsCoordinator::estimateSourceWorkload(std::uintptr_t hwnd) const
{
    if (!running_ || registrations_.isEmpty() || hwnd == 0) { return {}; }

    int baseInterval = baseIntervalMs_;
    if (rephasePending_) {
        // The list can refresh while registration changes are waiting to be applied.
        const auto shortest = std::min_element(registrations_.cbegin(), registrations_.cend(),
            [](const Registration& left, const Registration& right) {
                return left.intervalMs < right.intervalMs;
            });
        baseInterval = shortest->intervalMs;
    }

    QList<StatisticsWorkloadInput> requests;
    const QSize frameSize = capturedFrameSizes_.value(hwnd);
    for (const auto& registration : registrations_) {
        if (registration.hwnd == hwnd) {
            requests.append({hwnd, frameSize, registration.region,
                             alignedStatisticsPeriod(registration.intervalMs, baseInterval)});
        }
    }
    return estimateStatisticsWorkload(requests);
}

void StatisticsCoordinator::scheduleRephase()
{
    if (registrations_.isEmpty()) {
        timer_->stop();
        scheduleOriginMs_.reset();
        sourcePhasesMs_.clear();
        capturedFrameSizes_.clear();
        phasesCommitted_ = false;
        rephasePending_ = false;
        if (running_) { emit workloadChanged(0); }
        return;
    }
    // Restoring a preset can register hundreds of regions in one event.
    // Apply only the final source set, before the next dispatch.
    rephasePending_ = true;
    if (running_ && (!timer_->isActive() || timer_->interval() != 0)) { timer_->start(0); }
}

void StatisticsCoordinator::rephaseRegistrations()
{
    rephasePending_ = false;
    baseIntervalMs_ = std::numeric_limits<int>::max();
    QSet<std::uintptr_t> sources;
    for (const auto& registration : std::as_const(registrations_)) {
        baseIntervalMs_ = std::min(baseIntervalMs_, registration.intervalMs);
        sources.insert(registration.hwnd);
    }
    capturedFrameSizes_.removeIf([&sources](QHash<std::uintptr_t, QSize>::iterator entry) {
        return !sources.contains(entry.key());
    });

    auto orderedSources = sources.values();
    std::sort(orderedSources.begin(), orderedSources.end());
    // Count distinct source windows, not regions. Recompute equal spacing when
    // sources or the base interval change; no account count or offset is fixed.
    sourcePhasesMs_.clear();
    for (qsizetype index = 0; index < orderedSources.size(); ++index) {
        sourcePhasesMs_.insert(orderedSources[index],
            static_cast<qint64>(baseIntervalMs_) * index / orderedSources.size());
    }
    for (auto iterator = registrations_.begin(); iterator != registrations_.end(); ++iterator) {
        // Re-align from the planned deadline. Using the current time here can
        // push an overdue source back a full period on every unrelated edit.
        iterator->nextDueMs = alignedDue(iterator->hwnd, iterator->intervalMs, iterator->nextDueMs);
    }
    emit workloadChanged(0);
}

qint64 StatisticsCoordinator::alignedPeriod(int intervalMs) const
{
    return alignedStatisticsPeriod(intervalMs, baseIntervalMs_);
}

qint64 StatisticsCoordinator::alignedDue(
    std::uintptr_t hwnd, int intervalMs, qint64 earliestMs) const
{
    const qint64 period = alignedPeriod(intervalMs);
    const qint64 origin = *scheduleOriginMs_ + sourcePhasesMs_.value(hwnd);
    const qint64 elapsed = std::max<qint64>(0, earliestMs - origin);
    return origin + ((elapsed + period - 1) / period) * period;
}

void StatisticsCoordinator::processDue()
{
    if (!running_) {
        return;
    }

    if (rephasePending_) { rephaseRegistrations(); }
    const qint64 nowMs = clock_();
    for (auto iterator = registrations_.begin(); iterator != registrations_.end(); ++iterator) {
        if (!iterator->inFlight) {
            continue;
        }
        if (iterator->nextDueMs <= nowMs) {
            const auto period = alignedPeriod(iterator->intervalMs);
            const auto missed = 1 + (nowMs - iterator->nextDueMs) / period;
            iterator->nextDueMs += missed * period;
            diagnostics_.skippedIntervals += missed;
            PerformanceRecorder::record("scheduler.skipped_intervals", 0, iterator->hwnd, missed);
        }
    }

    // Interactive frames share the pool. Leave statistics registrations live
    // until a worker is available so edits and newly due regions can still merge.
    int capacity = kMaximumCaptureConcurrency - diagnostics_.activeBatches - activeFrameCaptures_;
    while (capacity > 0) {
        std::optional<std::uintptr_t> selectedSource;
        qint64 selectedDue = std::numeric_limits<qint64>::max();
        for (const auto& registration : std::as_const(registrations_)) {
            const qint64 due = std::max(registration.nextDueMs,
                sourceReadyAtMs_.value(registration.hwnd));
            if (!registration.inFlight
                && due <= nowMs
                && due < selectedDue && !sourceBusy(registration.hwnd)) {
                selectedSource = registration.hwnd;
                selectedDue = due;
            }
        }
        if (!selectedSource.has_value()) {
            break;
        }
        phasesCommitted_ = true;
        if (PerformanceRecorder::enabled()) {
            PerformanceRecorder::record("scheduler.lateness", std::max<qint64>(0, nowMs - selectedDue) * 1000000,
                                        *selectedSource);
        }

        QList<ReplicaId> ids;
        for (const auto& registration : std::as_const(registrations_)) {
            if (!registration.inFlight
                && registration.hwnd == *selectedSource
                && registration.nextDueMs <= nowMs) {
                ids.append(registration.id);
            }
        }
        dispatchBatch(*selectedSource, ids, nowMs);
        --capacity;
    }
    armTimer();
}

void StatisticsCoordinator::dispatchBatch(
    std::uintptr_t hwnd,
    const QList<ReplicaId>& ids,
    qint64 nowMs)
{
    QList<Snapshot> snapshots;
    QList<std::optional<QRect>> regions;
    QList<PixelColorTarget> targets;
    QList<PixelStatisticsRequest> requests;
    snapshots.reserve(ids.size());
    if (plannedCapture_) { requests.reserve(ids.size()); }
    else { regions.reserve(ids.size()); }
    for (const ReplicaId id : ids) {
        auto iterator = registrations_.find(id);
        if (iterator == registrations_.end()) {
            continue;
        }
        iterator->inFlight = true;
        // Keep this source's phase after late dispatch; missed beats are not replayed.
        iterator->nextDueMs = alignedDue(hwnd, iterator->intervalMs, nowMs + 1);
        snapshots.append(Snapshot{id, hwnd, iterator->region, iterator->version, nowMs});
        if (plannedCapture_) {
            requests.append({iterator->region, iterator->targets});
        } else {
            regions.append(iterator->region);
            for (const auto& target : iterator->targets) {
                if (!targets.contains(target)) { targets.append(target); }
            }
        }
    }
    if (snapshots.isEmpty()) {
        return;
    }

    inFlightSources_.insert(hwnd);
    // Expired entries no longer enforce a limit; retire them so closed sources
    // do not accumulate. In-flight sources are still excluded independently.
    for (auto iterator = sourceReadyAtMs_.begin(); iterator != sourceReadyAtMs_.end();) {
        if (iterator.value() <= nowMs) { iterator = sourceReadyAtMs_.erase(iterator); }
        else { ++iterator; }
    }
    sourceReadyAtMs_.insert(hwnd, nowMs + kMinimumSourceCaptureIntervalMs);
    ++diagnostics_.activeBatches;
    diagnostics_.maximumActiveBatches = std::max(
        diagnostics_.maximumActiveBatches,
        diagnostics_.activeBatches);
    if (snapshots.size() > 1) {
        diagnostics_.mergedCaptures += static_cast<quint64>(snapshots.size() - 1);
        PerformanceRecorder::record("scheduler.merged_captures", 0, hwnd,
                                    static_cast<quint64>(snapshots.size() - 1));
    }

    const QPointer<StatisticsCoordinator> guard(this);
    const auto capture = capture_;
    const auto plannedCapture = plannedCapture_;
    const qint64 queuedAt = PerformanceRecorder::enabled() ? PerformanceRecorder::nowNs() : 0;
    executor_([guard, capture, plannedCapture, hwnd, snapshots, regions, targets, requests, queuedAt] {
        const qint64 startedAt = queuedAt != 0 ? PerformanceRecorder::nowNs() : 0;
        if (queuedAt != 0) {
            PerformanceRecorder::record("scheduler.worker_wait", startedAt - queuedAt, hwnd);
        }
        BatchOutcome outcome;
        try {
            if (plannedCapture) {
                outcome.capture = plannedCapture(hwnd, requests);
            } else {
                outcome.capture.results = capture(hwnd, regions, targets);
            }
            outcome.failed = outcome.capture.results.size() != snapshots.size();
        } catch (...) {
            outcome.failed = true;
        }
        const qint64 postedAt = queuedAt != 0 ? PerformanceRecorder::nowNs() : 0;
        if (queuedAt != 0) {
            PerformanceRecorder::record("scheduler.batch", postedAt - startedAt, hwnd,
                                        static_cast<quint64>(snapshots.size()), outcome.failed);
        }
        if (guard == nullptr) {
            return;
        }
        QMetaObject::invokeMethod(
            guard,
            [guard, hwnd, snapshots, postedAt, outcome = std::move(outcome)]() mutable {
                if (postedAt != 0) {
                    PerformanceRecorder::record("scheduler.ui_wait", PerformanceRecorder::nowNs() - postedAt, hwnd);
                }
                if (guard != nullptr) {
                    guard->completeBatch(
                        hwnd,
                        snapshots,
                        outcome.capture.results,
                        outcome.capture.frameSize,
                        outcome.failed);
                }
            },
            Qt::QueuedConnection);
    });
}

void StatisticsCoordinator::completeBatch(
    std::uintptr_t hwnd,
    const QList<Snapshot>& snapshots,
    const QList<std::optional<PixelStatistics>>& results,
    QSize capturedFrameSize,
    bool failed)
{
    const PerformanceScope timing("scheduler.delivery", hwnd);
    // Start the cooldown after completion, so a queued or slow PrintWindow
    // cannot be followed immediately by another request, including on failure.
    sourceReadyAtMs_.insert(hwnd, clock_() + kMinimumSourceCaptureIntervalMs);
    inFlightSources_.remove(hwnd);
    diagnostics_.activeBatches = std::max(0, diagnostics_.activeBatches - 1);
    if (failed) {
        ++diagnostics_.failedBatches;
    } else {
        ++diagnostics_.completedBatches;
    }

    const bool newFrameSize = !failed && !capturedFrameSize.isEmpty()
        && capturedFrameSizes_.value(hwnd) != capturedFrameSize;
    bool frameSizeUpdated = false;
    if (running_) {
        for (qsizetype index = 0; index < snapshots.size(); ++index) {
            const auto& snapshot = snapshots[index];
            auto iterator = registrations_.find(snapshot.id);
            if (iterator == registrations_.end()
                || iterator->version != snapshot.version
                || iterator->hwnd != snapshot.hwnd
                || iterator->region != snapshot.region) {
                PerformanceRecorder::record("scheduler.stale_results", 0, hwnd, 1);
                continue;
            }
            if (newFrameSize && !frameSizeUpdated) {
                capturedFrameSizes_.insert(hwnd, capturedFrameSize);
                frameSizeUpdated = true;
            }
            iterator->inFlight = false;
            if (failed || index >= results.size() || !results[index].has_value()) {
                emit statisticsUnavailable(snapshot.id);
                resultRecipients_.deliver(snapshot.id, std::nullopt);
            } else {
                PerformanceRecorder::record("scheduler.result_age",
                    std::max<qint64>(0, clock_() - snapshot.requestedAtMs) * 1000000, hwnd);
                emit statisticsReady(
                    snapshot.id,
                    results[index]->redCount,
                    results[index]->whiteCount);
                emit colorStatisticsReady(snapshot.id, *results[index]);
                resultRecipients_.deliver(snapshot.id, results[index]);
            }
        }
    }
    armTimer();
    if (frameSizeUpdated) { emit workloadChanged(hwnd); }
    if (isIdle()) { emit idle(); }
}

void StatisticsCoordinator::armTimer()
{
    if (!running_ || registrations_.isEmpty() || timer_ == nullptr) {
        if (timer_ != nullptr) {
            timer_->stop();
        }
        return;
    }
    // A completion may arrive between edits and the queued planning pass.
    if (rephasePending_) { return; }
    if (diagnostics_.activeBatches + activeFrameCaptures_ >= kMaximumCaptureConcurrency) {
        timer_->stop();
        return;
    }

    qint64 nextDueMs = std::numeric_limits<qint64>::max();
    for (const auto& registration : std::as_const(registrations_)) {
        if (registration.inFlight || sourceBusy(registration.hwnd)) {
            continue;
        }
        nextDueMs = std::min(nextDueMs, std::max(registration.nextDueMs,
            sourceReadyAtMs_.value(registration.hwnd)));
    }
    if (nextDueMs == std::numeric_limits<qint64>::max()) {
        timer_->stop();
        return;
    }
    const auto delay = std::clamp<qint64>(nextDueMs - clock_(), 0, std::numeric_limits<int>::max());
    timer_->start(static_cast<int>(delay));
}
