#pragma once

#include <cstdint>
#include <functional>
#include <limits>
#include <optional>

#include <QHash>
#include <QImage>
#include <QList>
#include <QObject>
#include <QRect>
#include <QSet>
#include <QSize>
#include <QThreadPool>

#include "features/replica/replica_manager.h"
#include "features/replica/statistics_capture.h"
#include "features/replica/statistics_result_recipients.h"

class QTimer;
struct StatisticsWorkloadEstimate;

using StatisticsClock = std::function<qint64()>;
using StatisticsCapture = std::function<QList<std::optional<PixelStatistics>>(
    std::uintptr_t,
    const QList<std::optional<QRect>>&)>;
using StatisticsExecutor = std::function<void(std::function<void()>)>;
using ColorStatisticsCapture = std::function<QList<std::optional<PixelStatistics>>(
    std::uintptr_t, const QList<std::optional<QRect>>&, const QList<PixelColorTarget>&)>;

struct StatisticsDiagnostics {
    quint64 completedBatches{};
    quint64 failedBatches{};
    quint64 skippedIntervals{};
    quint64 mergedCaptures{};
    int activeBatches{};
    int maximumActiveBatches{};
};

class StatisticsCoordinator final : public QObject {
    Q_OBJECT

public:
    StatisticsCoordinator(PlannedStatisticsCapture capture,
        std::function<QImage(std::uintptr_t)> frameCapture, QObject* parent = nullptr);
    StatisticsCoordinator(
        StatisticsClock clock,
        StatisticsCapture capture,
        StatisticsExecutor executor,
        QObject* parent = nullptr);
    StatisticsCoordinator(
        StatisticsClock clock, StatisticsCapture capture, StatisticsExecutor executor,
        std::function<QImage(std::uintptr_t)> frameCapture, QObject* parent);
    StatisticsCoordinator(
        StatisticsClock clock, ColorStatisticsCapture capture, StatisticsExecutor executor,
        QObject* parent = nullptr);
    StatisticsCoordinator(
        StatisticsClock clock, PlannedStatisticsCapture capture, StatisticsExecutor executor,
        QObject* parent = nullptr);
    ~StatisticsCoordinator() override;

    void upsert(
        ReplicaId id,
        std::uintptr_t hwnd,
        std::optional<QRect> region,
        int intervalMs,
        const QList<PixelColorTarget>& targets = defaultPixelColorTargets());
    void remove(ReplicaId id);
    // One lifetime-bound recipient per replica; public diagnostic signals remain available.
    void setResultHandler(ReplicaId id, QObject* owner, StatisticsResultHandler handler);
    void start();
    void stop();
    void processDue();
    [[nodiscard]] quint64 requestFrame(ReplicaId id, std::uintptr_t hwnd);
    void cancelFrame(ReplicaId id);
    // The preset editor has no replica. Reserve one recipient and one waiting request.
    static constexpr ReplicaId previewRecipient = std::numeric_limits<ReplicaId>::max();
    [[nodiscard]] quint64 requestPreviewFrame(std::uintptr_t hwnd);
    void cancelPreviewFrame(quint64 request);
    [[nodiscard]] bool isIdle() const noexcept;
    [[nodiscard]] bool hasActiveSampling() const noexcept { return running_ && !registrations_.isEmpty(); }

    [[nodiscard]] StatisticsDiagnostics diagnostics() const noexcept;
    [[nodiscard]] StatisticsWorkloadEstimate estimateSourceWorkload(std::uintptr_t hwnd) const;

signals:
    void samplingChanged(ReplicaId id, bool active);
    // A zero handle indicates a schedule change that may affect every source.
    void workloadChanged(std::uintptr_t hwnd);
    void statisticsReady(ReplicaId id, qint64 redCount, qint64 whiteCount);
    void colorStatisticsReady(ReplicaId id, const PixelStatistics& statistics);
    void statisticsUnavailable(ReplicaId id);
    void frameReady(ReplicaId id, quint64 request, const QImage& frame);
    void frameUnavailable(ReplicaId id, quint64 request, const QString& error);
    void idle();

private:
    struct Registration {
        ReplicaId id{};
        std::uintptr_t hwnd{};
        std::optional<QRect> region;
        int intervalMs{};
        quint64 version{};
        qint64 nextDueMs{};
        bool inFlight{};
        QList<PixelColorTarget> targets;
    };

    struct Snapshot {
        ReplicaId id{};
        std::uintptr_t hwnd{};
        std::optional<QRect> region;
        quint64 version{};
        qint64 requestedAtMs{};
    };

    void initialize();
    void scheduleRephase();
    void rephaseRegistrations();
    [[nodiscard]] bool sourceBusy(std::uintptr_t hwnd) const;
    void dispatchPendingPreview();
    void dispatchFrame(ReplicaId id, std::uintptr_t hwnd, quint64 request);
    [[nodiscard]] qint64 alignedPeriod(int intervalMs) const;
    [[nodiscard]] qint64 alignedDue(std::uintptr_t hwnd, int intervalMs, qint64 earliestMs) const;
    void dispatchBatch(std::uintptr_t hwnd, const QList<ReplicaId>& ids, qint64 nowMs);
    void completeBatch(
        std::uintptr_t hwnd,
        const QList<Snapshot>& snapshots,
        const QList<std::optional<PixelStatistics>>& results,
        QSize capturedFrameSize,
        bool failed);
    void armTimer();

    StatisticsClock clock_;
    ColorStatisticsCapture capture_;
    PlannedStatisticsCapture plannedCapture_;
    StatisticsExecutor executor_;
    std::function<QImage(std::uintptr_t)> frameCapture_;
    QHash<ReplicaId, quint64> frameRequests_;
    QHash<ReplicaId, std::uintptr_t> inFlightFrames_;
    std::uintptr_t pendingPreviewSource_{};
    bool previewInFlight_{};
    int activeFrameCaptures_{};
    quint64 nextFrameRequest_{1};
    QHash<ReplicaId, Registration> registrations_;
    QHash<std::uintptr_t, QSize> capturedFrameSizes_;
    StatisticsResultRecipients resultRecipients_{this};
    QSet<std::uintptr_t> inFlightSources_;
    // Retained across registration edits and stop/start to prevent capture bursts.
    QHash<std::uintptr_t, qint64> sourceReadyAtMs_;
    QThreadPool threadPool_;
    QThreadPool previewPool_;
    QTimer* timer_{};
    StatisticsDiagnostics diagnostics_;
    quint64 nextVersion_{1};
    std::optional<qint64> scheduleOriginMs_;
    QHash<std::uintptr_t, qint64> sourcePhasesMs_;
    bool phasesCommitted_{};
    bool rephasePending_{};
    int baseIntervalMs_{};
    bool running_{false};
    bool ownsExecutor_{false};
};
