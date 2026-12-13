#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"
#include "ui/replica_lifecycle_coordinator.h"
#include "ui/replica_restore_coordinator.h"

#include <QTimer>
#include "platform/window_catalog.h"
#include "ui/pages/replica_list/replica_list_page.h"
#include "ui/region_capture_controller.h"
#include "ui/replica_binding.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

const ReplicaRegistry& MainWindow::registry() const noexcept
{
    return services_.workspace.registry();
}

ReplicaWindow* MainWindow::createReplica()
{
    QList<WindowInfo> sourceOptions;
    try {
        sourceOptions = services_.catalog.windows();
    } catch (const NativeException&) {
    }
    return services_.workspace.create(sourceOptions);
}

void MainWindow::presentReplica(ReplicaWindow* createdWindow, ReplicaRow* row,
    const QList<WindowInfo>& sourceOptions)
{
    const auto id = createdWindow->replicaId();
    createdWindow->setGlobalColorLogicManaged(true);
    createdWindow->setDesktopPetMode(services_.policy.desktopPetMode);
    createdWindow->setPresentationSuppressed(
        services_.policy.presentationSuppressed() || services_.policy.regionCapture);
    createdWindow->setRegionPresets(services_.config.regionPresets);
    createdWindow->setColorRules(services_.config.colorRules);
    createdWindow->setAutomaticActivationEnabled(
        services_.policy.automaticActivation(services_.config.activateSourceOnColorLogicTrigger));
    createdWindow->setAutomaticActivationCooldownMs(
        services_.config.automaticActivationCooldownMs);
    createdWindow->setRaiseOnClickEnabled(services_.config.raiseReplicaOnClick);
    connect(
        row,
        &ReplicaRow::reorderRequested,
        this,
        &MainWindow::reorderReplicaRow);
    row->setRegionPresets(services_.config.regionPresets);
    connect(row, &ReplicaRow::copyRequested, this, [this, id] {
        static_cast<void>(duplicateReplica(id));
    });
    connect(row, &ReplicaRow::syncToRequested, this, [this, id] {
        showSyncReplicasDialog(id);
    });
    connect(row, &ReplicaRow::regionRecaptureRequested, this, [this, id] {
        services_.capture.beginScreenRegionCapture(id);
    });
    connect(row, &ReplicaRow::sourceOptionsRequested, this, [this, id] {
        if (auto* target = registry().row(id)) {
            try {
                target->setSourceOptions(services_.catalog.windows(true));
            } catch (const NativeException&) {
            }
        }
    });
    row->setSourceOptions(sourceOptions);
    connectReplicaSignals(createdWindow, row);
    ReplicaBinding::attach(services_.replicas, *createdWindow, *row, createdWindow,
        [this] { return services_.restore.inProgress(); });
    // Resolve logic bindings only after the row and controller agree on the preset.
    const auto refreshRegion = [this] {
        refreshReplicaFilters();
        refreshReplicaGroups();
        services_.colorLogic.refreshWindows();
    };
    connect(row, &ReplicaRow::regionPresetChanged, this, refreshRegion);
    connect(createdWindow, &ReplicaWindow::regionCaptureChanged, this, refreshRegion);
    row->setWindowSize(createdWindow->size());
    connect(row, &ReplicaRow::saveRegionPresetRequested, this, [this, id] {
        saveRegionPresetFromReplica(id);
    });
    replicaListPage_->addRow(row);
    refreshReplicaFilters();
    refreshReplicaGroups();

    const auto offset = static_cast<int>(((id - 1) % 10) * 24);
    createdWindow->move(x() + width() + 18 + offset, y() + 40 + offset);
    row->setWindowPosition(createdWindow->pos());
    createdWindow->show();
    applyRuntimePolicy();
    scheduleReplicaOverlapOrder();
    refreshSummary();
    updateFlashAggregate();
    schedulePersistReplicas();
    refreshReplicaListSize();
    if (!services_.restore.inProgress()) { services_.colorLogic.refreshWindows(); }
}

ReplicaWindow* MainWindow::duplicateReplica(ReplicaId id)
{
    if (!registry().window(id)) { return nullptr; }
    QList<WindowInfo> available;
    try { available = services_.catalog.windows(); }
    catch (const NativeException&) {}
    auto* copy = services_.restore.duplicateReplica(id, available);
    if (copy != nullptr && replicaListPage_ != nullptr) {
        const QPointer<ReplicaRow> row(registry().row(copy->replicaId()));
        QTimer::singleShot(0, this, [this, row] {
            if (row != nullptr) { replicaListPage_->ensureRowVisible(row); }
        });
    }
    schedulePersistReplicas();
    return copy;
}

std::size_t MainWindow::activeReplicaCount() const noexcept
{
    return services_.replicas.count();
}

QList<ReplicaWindow*> MainWindow::replicaWindows() const
{
    return services_.workspace.orderedWindows();
}

QList<ReplicaRow*> MainWindow::replicaRows() const
{
    return services_.workspace.orderedRows();
}

void MainWindow::onReplicasRemoved(const QList<ReplicaId>& ids)
{
    for (const auto id : ids) {
        suppressedWindowStates_.remove(id);
        if (!shutdown_.closing()) { services_.capture.replicaClosed(id); }
    }
    if (shutdown_.closing()) { return; }
    refreshReplicaFilters();
    refreshReplicaGroups();
    refreshSummary();
    updateFlashAggregate();
    scheduleReplicaOverlapOrder();
    schedulePersistReplicas();
    refreshReplicaListSize();
    services_.colorLogic.refreshWindows();
}

void MainWindow::closeReplica(ReplicaId id)
{
    services_.workspace.closeReplica(id);
}

void MainWindow::closeAllReplicas()
{
    services_.workspace.closeAll();
}
