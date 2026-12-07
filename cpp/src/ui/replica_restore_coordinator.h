#pragma once

#include <functional>

#include <QHash>
#include <QList>
#include <QObject>

#include "features/replica/replica_manager.h"

class QTimer;
class QWidget;
class ReplicaController;
class ReplicaRow;
class ReplicaWindow;
class StatisticsCoordinator;
class WindowCatalog;
struct AppConfig;
struct ReplicaConfig;
struct WindowInfo;

class ReplicaRestoreCoordinator final : public QObject {
    Q_OBJECT

public:
    using CreateReplica = std::function<ReplicaWindow*(const QList<WindowInfo>&)>;

    ReplicaRestoreCoordinator(WindowCatalog& catalog, AppConfig& config,
        ReplicaController& replicaController, const QHash<ReplicaId, ReplicaWindow*>& windows,
        const QHash<ReplicaId, ReplicaRow*>& rows, const QWidget& host, CreateReplica createReplica);

    void restoreWorkspace(QTimer* persistTimer, StatisticsCoordinator& statistics, bool rebuild = false);
    void restorePending();
    ReplicaWindow* restoreReplica(const ReplicaConfig& config,
        const QList<WindowInfo>& availableWindows, const WindowInfo* sourceOverride = nullptr,
        bool useDefaultPosition = false);
    [[nodiscard]] QList<ReplicaConfig> synchronizeBindings(
        const QList<ReplicaConfig>& replicas, bool materialize, bool createMissing = true);
    [[nodiscard]] bool inProgress() const noexcept { return restoring_; }
    void stop() noexcept { stopped_ = true; }

signals:
    void replicasRestored();
    void workspaceRestored();
    void bindingsApplied();

private:
    void restoreConfigured();
    void retryReplicaRegionRestore(ReplicaId id, int remainingAttempts);

    WindowCatalog& catalog_;
    AppConfig& config_;
    ReplicaController& replicaController_;
    const QHash<ReplicaId, ReplicaWindow*>& windows_;
    const QHash<ReplicaId, ReplicaRow*>& rows_;
    const QWidget& host_;
    CreateReplica createReplica_;
    bool restoring_{};
    bool stopped_{};
};
