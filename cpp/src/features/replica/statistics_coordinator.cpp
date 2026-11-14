#include "features/replica/statistics_coordinator.h"
#include "config/config_types.h"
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
constexpr int kMinimumTimerDelayMs = 5;
constexpr int kMaximumTimerDelayMs = 1000;
constexpr int kMinimumSourceCaptureIntervalMs = kStatisticsIntervalMinimumMs;

struct BatchOutcome {
    QList<std::optional<PixelStatistics>> results;
    bool failed{};
};

} // namespace

StatisticsCoordinator::StatisticsCoordinator(NativeGateway& gateway, QObject* parent)
    : QObject(parent)
{
    auto elapsed = std::make_shared<QElapsedTimer>();
    elapsed->start();
    clock_ = [elapsed] { return elapsed->elapsed(); };
    plannedCapture_ = [&gateway](
                   std::uintptr_t hwnd, const QList<PixelStatisticsRequest>& requests) {
        return gateway.captureWindowStatisticsRequests(hwnd, requests);
    };
    frameCapture_ = gateway.frameCaptureFunction();
    ownsExecutor_ = true;
    threadPool_.setMaxThreadCount(kMaximumCaptureConcurrency);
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
    if (ownsExecutor_) { threadPool_.waitForDone(); }
}

StatisticsCoordinator::StatisticsCoordinator(
    StatisticsClock clock, PlannedStatisticsCapture capture, StatisticsExecutor executor,
    QObject* parent)
    : QObject(parent), clock_(std::move(clock)), plannedCapture_(std::move(capture)),
      executor_(std::move(executor))
{
    initialize();
}

void StatisticsCoordinator::setResultHandler(
    ReplicaId id, QObject* owner, StatisticsResultHandler handler)
{
    auto previous = resultHandlers_.find(id);
    if (previous != resultHandlers_.end()) {
        disconnect(previous->destroyed);
        resultHandlers_.erase(previous);
    }
    if (!owner || !handler) { return; }
    const auto destroyed = connect(owner, &QObject::destroyed, this,
        [this, id] { resultHandlers_.remove(id); });
    resultHandlers_.insert(id, {owner, std::move(handler), destroyed});
}

void StatisticsCoordinator::deliverResult(
    ReplicaId id, const std::optional<PixelStatistics>& result)
{
    const auto found = resultHandlers_.constFind(id);
    if (found == resultHandlers_.cend() || !found->owner) { return; }
    // The callback may remove or replace its own subscription.
    const auto callback = found->callback;
    callback(result);
}

void StatisticsCoordinator::initialize()
{
    setObjectName(QStringLiteral("statisticsCoordinator"));
    timer_ = new QTimer(this);
    timer_->setSingleShot(true);
    timer_->setTimerType(Qt::CoarseTimer);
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

    registrations_.insert(id, Registration{
        id,
        hwnd,
        std::move(region),
        intervalMs,
        nextVersion_++,
        clock_(),
        false,
        normalizedTargets,
    });
    rephaseRegistrations();
    armTimer();
}

void StatisticsCoordinator::remove(ReplicaId id)
{
    if (registrations_.remove(id)) {
        rephaseRegistrations();
        armTimer();
    }
}

void StatisticsCoordinator::start()
{
    if (running_) {
        return;
    }
    running_ = true;
    rephaseRegistrations();
    armTimer();
}

void StatisticsCoordinator::stop()
{
    if (!running_ && !ownsExecutor_) {
        return;
    }
    running_ = false;
    if (timer_ != nullptr) {
        timer_->stop();
    }
    registrations_.clear();
    scheduleOriginMs_.reset();
    sourcePhasesMs_.clear();
    phasesCommitted_ = false;
    frameRequests_.clear();
}

bool StatisticsCoordinator::isIdle() const noexcept
{
    return diagnostics_.activeBatches == 0 && activeFrameCaptures_ == 0;
}

void StatisticsCoordinator::cancelFrame(ReplicaId id) { frameRequests_.remove(id); }

quint64 StatisticsCoordinator::requestFrame(ReplicaId id, std::uintptr_t hwnd)
{
    if (!running_ || !frameCapture_ || id == 0 || hwnd == 0
        || activeFrameCaptures_ >= kMaximumCaptureConcurrency
        || inFlightFrames_.contains(id) || inFlightFrames_.values().contains(hwnd)
        || inFlightSources_.contains(hwnd)) { return 0; }
    const auto request = nextFrameRequest_++;
    frameRequests_.insert(id, request);
    inFlightFrames_.insert(id, hwnd);
    ++activeFrameCaptures_;
    const auto capture = frameCapture_;
    const QPointer<StatisticsCoordinator> guard(this);
    executor_([capture, guard, id, hwnd, request] {
        QImage image;
        QString error;
        try { image = capture(hwnd); }
        catch (const std::exception& failure) { error = QString::fromUtf8(failure.what()); }
        catch (...) { error = QStringLiteral("Unknown capture failure"); }
        if (!guard) { return; }
        QMetaObject::invokeMethod(guard, [guard, id, request, image = std::move(image), error] {
            if (!guard) { return; }
            --guard->activeFrameCaptures_;
            guard->inFlightFrames_.remove(id);
            if (guard->running_ && guard->frameRequests_.value(id) == request) {
                guard->frameRequests_.remove(id);
                if (error.isEmpty() && !image.isNull()) { emit guard->frameReady(id, request, image); }
                else { emit guard->frameUnavailable(id, request, error); }
            }
            guard->armTimer();
            if (guard->isIdle()) { emit guard->idle(); }
        }, Qt::QueuedConnection);
    });
    return request;
}

StatisticsDiagnostics StatisticsCoordinator::diagnostics() const noexcept
{
    return diagnostics_;
}

void StatisticsCoordinator::rephaseRegistrations()
{
    if (registrations_.isEmpty()) {
        scheduleOriginMs_.reset();
        sourcePhasesMs_.clear();
        phasesCommitted_ = false;
        return;
    }

    baseIntervalMs_ = std::numeric_limits<int>::max();
    QSet<std::uintptr_t> sources;
    for (const auto& registration : std::as_const(registrations_)) {
        baseIntervalMs_ = std::min(baseIntervalMs_, registration.intervalMs);
        sources.insert(registration.hwnd);
    }

    const qint64 nowMs = clock_();
    if (!scheduleOriginMs_) { scheduleOriginMs_ = nowMs; }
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
        iterator->nextDueMs = alignedDue(iterator->hwnd, iterator->intervalMs,
            phasesCommitted_ ? std::max(nowMs, iterator->nextDueMs) : nowMs);
    }
}

qint64 StatisticsCoordinator::alignedPeriod(int intervalMs) const
{
    // Round up: alignment must never increase the configured sample frequency.
    return ((static_cast<qint64>(intervalMs) + baseIntervalMs_ - 1) / baseIntervalMs_)
        * baseIntervalMs_;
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

    const qint64 nowMs = clock_();
    for (auto iterator = registrations_.begin(); iterator != registrations_.end(); ++iterator) {
        if (!iterator->inFlight) {
            continue;
        }
        while (iterator->nextDueMs <= nowMs) {
            iterator->nextDueMs += alignedPeriod(iterator->intervalMs);
            ++diagnostics_.skippedIntervals;
            PerformanceRecorder::record("scheduler.skipped_intervals", 0, iterator->hwnd, 1);
        }
    }

    int capacity = kMaximumCaptureConcurrency - diagnostics_.activeBatches;
    while (capacity > 0) {
        std::optional<std::uintptr_t> selectedSource;
        qint64 selectedDue = std::numeric_limits<qint64>::max();
        for (const auto& registration : std::as_const(registrations_)) {
            const qint64 due = std::max(registration.nextDueMs,
                sourceReadyAtMs_.value(registration.hwnd));
            if (!registration.inFlight
                && due <= nowMs
                && !inFlightSources_.contains(registration.hwnd)
                && !inFlightFrames_.values().contains(registration.hwnd)
                && due < selectedDue) {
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
    regions.reserve(ids.size());
    for (const ReplicaId id : ids) {
        auto iterator = registrations_.find(id);
        if (iterator == registrations_.end()) {
            continue;
        }
        iterator->inFlight = true;
        // Keep this source's phase after late dispatch; missed beats are not replayed.
        iterator->nextDueMs = alignedDue(hwnd, iterator->intervalMs, nowMs + 1);
        snapshots.append(Snapshot{id, hwnd, iterator->region, iterator->version, nowMs});
        regions.append(iterator->region);
        if (plannedCapture_) {
            requests.append({iterator->region, iterator->targets});
        } else {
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
            outcome.results = plannedCapture ? plannedCapture(hwnd, requests)
                                             : capture(hwnd, regions, targets);
            outcome.failed = outcome.results.size() != snapshots.size();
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
                        outcome.results,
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
            iterator->inFlight = false;
            if (failed || index >= results.size() || !results[index].has_value()) {
                emit statisticsUnavailable(snapshot.id);
                deliverResult(snapshot.id, std::nullopt);
            } else {
                PerformanceRecorder::record("scheduler.result_age",
                    std::max<qint64>(0, clock_() - snapshot.requestedAtMs) * 1000000, hwnd);
                emit statisticsReady(
                    snapshot.id,
                    results[index]->redCount,
                    results[index]->whiteCount);
                emit colorStatisticsReady(snapshot.id, *results[index]);
                deliverResult(snapshot.id, results[index]);
            }
        }
    }
    armTimer();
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
    if (diagnostics_.activeBatches >= kMaximumCaptureConcurrency) {
        timer_->stop();
        return;
    }

    qint64 nextDueMs = std::numeric_limits<qint64>::max();
    for (const auto& registration : std::as_const(registrations_)) {
        if (registration.inFlight || inFlightSources_.contains(registration.hwnd)
            || inFlightFrames_.values().contains(registration.hwnd)) {
            continue;
        }
        nextDueMs = std::min(nextDueMs, std::max(registration.nextDueMs,
            sourceReadyAtMs_.value(registration.hwnd)));
    }
    if (nextDueMs == std::numeric_limits<qint64>::max()) {
        timer_->stop();
        return;
    }
    const qint64 remaining = nextDueMs - clock_();
    timer_->start(static_cast<int>(std::clamp<qint64>(
        remaining,
        kMinimumTimerDelayMs,
        kMaximumTimerDelayMs)));
}
