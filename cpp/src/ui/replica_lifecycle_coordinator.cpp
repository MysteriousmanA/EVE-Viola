#include "ui/replica_lifecycle_coordinator.h"

#include <memory>
#include <utility>
#include <QUuid>

#include "features/replica/replica_controller.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

namespace {

class ReplicaOwner final : public CloseableReplica {
public:
    explicit ReplicaOwner(std::unique_ptr<ReplicaWindow> window)
        : window_(std::move(window)) {}

    void closeReplica() noexcept override { window_->close(); }

private:
    std::unique_ptr<ReplicaWindow> window_;
};

} // namespace

ReplicaLifecycleCoordinator::ReplicaLifecycleCoordinator(ReplicaController& controller,
    ReplicaWindowServices services, ActivationCoordinator& activation, AudioFeedbackManager& audio)
    : controller_(controller)
    , services_(std::move(services))
    , activation_(activation)
    , audio_(audio)
{
}

ReplicaWindow* ReplicaLifecycleCoordinator::create(const QList<WindowInfo>& sources)
{
    ReplicaWindow* window = nullptr;
    std::unique_ptr<ReplicaRow> row;
    // Use the explicit controller removal path for both ordinary and batch closes.
    const auto id = controller_.create([&](ReplicaId replicaId, ReplicaManager::CloseCallback) {
        auto owned = std::make_unique<ReplicaWindow>(replicaId, services_, activation_, audio_);
        window = owned.get();
        row = std::make_unique<ReplicaRow>(replicaId);
        return std::make_unique<ReplicaOwner>(std::move(owned));
    });
    controller_.update(id, [](ReplicaConfig& config) {
        config.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    });
    registry_.entries_.insert(id, {window, row.get()});
    // Never destroy a window from its own closeEvent. A rebuild may already
    // have retired this ID by the time the queued notification arrives.
    connect(window, &ReplicaWindow::closed, this,
        [this](ReplicaId closed) { unregisterReplicas({closed}); }, Qt::QueuedConnection);
    connect(row.get(), &ReplicaRow::closeRequested, window, &QWidget::close);
    connect(row.get(), &ReplicaRow::sourceSelectionRequested, window, &ReplicaWindow::selectSource);

    // The host places the row in its layout and wires presentation synchronously.
    auto* view = row.release();
    emit replicaCreated(window, view, sources);
    return window;
}

void ReplicaLifecycleCoordinator::unregisterReplicas(const QList<ReplicaId>& ids)
{
    QList<ReplicaId> removed;
    for (const auto id : ids) {
        if (!registry_.entries_.contains(id)) { continue; }
        const auto row = registry_.entries_.take(id).row;
        if (row) {
            // A queued edit can still reach the old row before deferred deletion.
            row->blockSignals(true);
            row->hide();
            row->deleteLater();
        }
        static_cast<void>(controller_.remove(id));
        removed.append(id);
    }
    if (!removed.isEmpty()) { emit replicasRemoved(removed); }
}

void ReplicaLifecycleCoordinator::closeReplica(ReplicaId id)
{
    if (auto* window = registry_.window(id)) { window->close(); }
}

void ReplicaLifecycleCoordinator::closeAll()
{
    for (const auto id : controller_.ids()) { closeReplica(id); }
}

void ReplicaLifecycleCoordinator::retireReplicas(const QList<ReplicaId>& ids)
{
    // Finish just this batch after closeEvent, without pumping unrelated events.
    for (const auto id : ids) { closeReplica(id); }
    unregisterReplicas(ids);
}

void ReplicaLifecycleCoordinator::clearWorkspace()
{
    controller_.clearDormant();
    retireReplicas(controller_.ids());
}

QList<ReplicaWindow*> ReplicaLifecycleCoordinator::orderedWindows() const
{
    QList<ReplicaWindow*> result;
    for (const auto id : controller_.ids()) {
        if (auto* window = registry_.window(id)) { result.append(window); }
    }
    return result;
}

QList<ReplicaRow*> ReplicaLifecycleCoordinator::orderedRows() const
{
    QList<ReplicaRow*> result;
    for (const auto id : controller_.ids()) {
        if (auto* row = registry_.row(id)) { result.append(row); }
    }
    return result;
}
