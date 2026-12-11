#pragma once

#include <functional>

#include <QHash>
#include <QList>
#include <QObject>

#include "config/config_types.h"
#include "features/replica/replica_manager.h"

class QWidget;
class ReplicaController;
class ReplicaRow;
class ReplicaWindow;
class StatisticsCoordinator;
struct WindowSnapshot;
struct WindowInfo;

class ReplicaRestoreCoordinator final : public QObject {
    Q_OBJECT

public:
    using CreateReplica = std::function<ReplicaWindow*(const QList<WindowInfo>&)>;

    struct Settings {
        QList<ReplicaConfig>& replicas;
        QList<LogicBindingConfig>& logicBindings;
        const QList<ColorRule>& colorRules;
        const QList<RegionPreset>& regionPresets;
        const QList<PixelColorTarget>& colorTolerances;
        const QSet<QString>& lockedReplicaSizeIds;
        const bool& restoreWindowsWithGame;
    };

    ReplicaRestoreCoordinator(Settings config,
        ReplicaController& replicaController, const QHash<ReplicaId, ReplicaWindow*>& windows,
        const QHash<ReplicaId, ReplicaRow*>& rows, const QWidget& host, CreateReplica createReplica);

    void restoreWorkspace(StatisticsCoordinator& statistics, const WindowSnapshot& snapshot, bool rebuild = false);
    void restorePending(const QList<WindowInfo>& available);
    ReplicaWindow* restoreReplica(const ReplicaConfig& config,
        const QList<WindowInfo>& availableWindows, const WindowInfo* sourceOverride = nullptr,
        bool useDefaultPosition = false);
    void synchronizeLiveBindings(const WindowSnapshot& snapshot, bool createMissing);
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
        bool materialize, bool createMissing);
    void restoreConfigured(const WindowSnapshot& snapshot);
    void retryReplicaRegionRestore(ReplicaId id, int remainingAttempts);

    Settings config_;
    ReplicaController& replicaController_;
    const QHash<ReplicaId, ReplicaWindow*>& windows_;
    const QHash<ReplicaId, ReplicaRow*>& rows_;
    const QWidget& host_;
    CreateReplica createReplica_;
    bool restoring_{};
    bool createOnRecovery_{};
    bool stopped_{};
};
