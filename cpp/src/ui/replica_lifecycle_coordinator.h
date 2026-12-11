#pragma once

#include <QObject>

#include "ui/replica_registry.h"
#include "ui/replica_window_services.h"

class ActivationCoordinator;
class AudioFeedbackManager;
class ReplicaController;

class ReplicaLifecycleCoordinator final : public QObject {
    Q_OBJECT
public:
    ReplicaLifecycleCoordinator(ReplicaController& controller, ReplicaWindowServices services,
        ActivationCoordinator& activation, AudioFeedbackManager& audio);

    [[nodiscard]] const ReplicaRegistry& registry() const noexcept { return registry_; }
    [[nodiscard]] QList<ReplicaWindow*> orderedWindows() const;
    [[nodiscard]] QList<ReplicaRow*> orderedRows() const;
    [[nodiscard]] ReplicaWindow* create(const QList<WindowInfo>& sources);
    void closeReplica(ReplicaId id);
    // Ordinary closes retire after closeEvent. A workspace reset must finish
    // synchronously before another set of windows can be restored.
    void closeAll();
    void retireReplicas(const QList<ReplicaId>& ids);
    void clearWorkspace();

signals:
    void replicaCreated(ReplicaWindow* window, ReplicaRow* row, const QList<WindowInfo>& sources);
    void replicasRemoved(const QList<ReplicaId>& ids);

private:
    void unregisterReplicas(const QList<ReplicaId>& ids);

    ReplicaController& controller_;
    ReplicaWindowServices services_;
    ActivationCoordinator& activation_;
    AudioFeedbackManager& audio_;
    ReplicaRegistry registry_;
};
