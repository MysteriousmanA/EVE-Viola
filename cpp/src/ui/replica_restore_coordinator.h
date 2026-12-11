#pragma once

#include <QList>
#include <QObject>
#include <QSet>
#include <functional>

#include "config/config_types.h"
#include "features/replica/replica_manager.h"

class QWidget;
class ReplicaController;
class ReplicaLifecycleCoordinator;
class ReplicaWindow;
class StatisticsCoordinator;
struct WindowSnapshot;
struct WindowInfo;

class ReplicaRestoreCoordinator final : public QObject {
    Q_OBJECT

public:
    struct Settings {
        QList<ReplicaConfig>& replicas;
        QList<LogicBindingConfig>& logicBindings;
        const QList<ColorRule>& colorRules;
        const QList<RegionPreset>& regionPresets;
        const QList<PixelColorTarget>& colorTolerances;
        const QSet<QString>& lockedReplicaSizeIds;
        const bool& restoreWindowsWithGame;
    };

    ReplicaRestoreCoordinator(Settings config, ReplicaController& replicaController,
        ReplicaLifecycleCoordinator& lifecycle, const QWidget& host);

    void restoreWorkspace(StatisticsCoordinator& statistics, const WindowSnapshot& snapshot, bool rebuild = false);
    void restorePending(const QList<WindowInfo>& available);
    ReplicaWindow* duplicateReplica(ReplicaId id, const QList<WindowInfo>& available);
    ReplicaWindow* restoreReplica(const ReplicaConfig& config,
        const QList<WindowInfo>& availableWindows, const WindowInfo* sourceOverride = nullptr,
        bool useDefaultPosition = false);
    void synchronizeLiveBindings(const WindowSnapshot& snapshot, bool createMissing);
    // Keep the new workspace only if the caller can activate the prepared bindings.
    [[nodiscard]] bool tryBindings(const WindowSnapshot& snapshot, QList<LogicBindingConfig> proposed,
        const std::function<bool()>& activate);
    [[nodiscard]] bool inProgress() const noexcept { return restoring_; }
    void stop() noexcept { stopped_ = true; }

signals:
    void aboutToRestoreReplicas();
    void replicasRestored();
    void workspaceRestored();
    void bindingsApplied();
    void deferredBindingsRestored();

private:
    [[nodiscard]] QList<ReplicaConfig> synchronizeBindings(
        const QList<ReplicaConfig>& replicas, const QList<WindowInfo>& sources,
        bool materialize, bool createMissing, QList<ReplicaId>* created = nullptr);
    void restoreConfigured(const WindowSnapshot& snapshot);
    void retryReplicaRegionRestore(ReplicaId id, int remainingAttempts);

    Settings config_;
    ReplicaController& replicaController_;
    ReplicaLifecycleCoordinator& lifecycle_;
    const QWidget& host_;
    bool restoring_{};
    bool createOnRecovery_{};
    bool stopped_{};
};
