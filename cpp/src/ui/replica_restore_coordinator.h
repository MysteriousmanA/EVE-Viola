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
class WindowCatalog;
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

    ReplicaRestoreCoordinator(WindowCatalog& catalog, Settings config,
        ReplicaController& replicaController, const QHash<ReplicaId, ReplicaWindow*>& windows,
        const QHash<ReplicaId, ReplicaRow*>& rows, const QWidget& host, CreateReplica createReplica);

    void restoreWorkspace(StatisticsCoordinator& statistics, bool rebuild = false);
    void restorePending();
    ReplicaWindow* restoreReplica(const ReplicaConfig& config,
        const QList<WindowInfo>& availableWindows, const WindowInfo* sourceOverride = nullptr,
        bool useDefaultPosition = false);
    void synchronizeLiveBindings(bool createMissing);
    [[nodiscard]] bool inProgress() const noexcept { return restoring_; }
    void stop() noexcept { stopped_ = true; }

signals:
    void aboutToRestoreReplicas();
    void replicasRestored();
    void workspaceRestored();
    void bindingsApplied();

private:
    [[nodiscard]] QList<ReplicaConfig> synchronizeBindings(
        const QList<ReplicaConfig>& replicas, bool materialize, bool createMissing = true);
    void restoreConfigured();
    void retryReplicaRegionRestore(ReplicaId id, int remainingAttempts);

    WindowCatalog& catalog_;
    Settings config_;
    ReplicaController& replicaController_;
    const QHash<ReplicaId, ReplicaWindow*>& windows_;
    const QHash<ReplicaId, ReplicaRow*>& rows_;
    const QWidget& host_;
    CreateReplica createReplica_;
    bool restoring_{};
    bool stopped_{};
};
