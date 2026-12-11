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
    return replicaLifecycle_->registry();
}

ReplicaWindow* MainWindow::createReplica()
{
    QList<WindowInfo> sourceOptions;
    try {
        sourceOptions = windowCatalog_->windows();
    } catch (const NativeException&) {
    }
    return replicaLifecycle_->create(sourceOptions);
}

void MainWindow::presentReplica(ReplicaWindow* createdWindow, ReplicaRow* row,
    const QList<WindowInfo>& sourceOptions)
{
    const auto id = createdWindow->replicaId();
    createdWindow->setGlobalColorLogicManaged(true);
    createdWindow->setDesktopPetMode(runtimePolicy_.desktopPetMode);
    createdWindow->setPresentationSuppressed(
        runtimePolicy_.presentationSuppressed() || runtimePolicy_.regionCapture);
    createdWindow->setRegionPresets(config_.regionPresets);
    createdWindow->setColorRules(config_.colorRules);
    createdWindow->setAutomaticActivationEnabled(
        runtimePolicy_.automaticActivation(config_.activateSourceOnColorLogicTrigger));
    createdWindow->setAutomaticActivationCooldownMs(
        config_.automaticActivationCooldownMs);
    createdWindow->setRaiseOnClickEnabled(config_.raiseReplicaOnClick);
    connect(
        row,
        &ReplicaRow::reorderRequested,
        this,
        &MainWindow::reorderReplicaRow);
    row->setRegionPresets(config_.regionPresets);
    connect(row, &ReplicaRow::copyRequested, this, [this, id] {
        static_cast<void>(duplicateReplica(id));
    });
    connect(row, &ReplicaRow::syncToRequested, this, [this, id] {
        showSyncReplicasDialog(id);
    });
    connect(row, &ReplicaRow::regionRecaptureRequested, this, [this, id] {
        regionCaptureController_->beginScreenRegionCapture(id);
    });
    connect(row, &ReplicaRow::sourceOptionsRequested, this, [this, id] {
        if (auto* target = registry().row(id)) {
            try {
                target->setSourceOptions(windowCatalog_->windows(true));
            } catch (const NativeException&) {
            }
        }
    });
    row->setSourceOptions(sourceOptions);
    connectReplicaSignals(createdWindow, row);
    ReplicaBinding::attach(replicaController_, *createdWindow, *row, createdWindow,
        [this] { return replicaRestore_->inProgress(); });
    // Resolve logic bindings only after the row and controller agree on the preset.
    const auto refreshRegion = [this] {
        refreshReplicaFilters();
        refreshReplicaGroups();
        colorLogic_->refreshWindows();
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
    if (!replicaRestore_->inProgress()) { colorLogic_->refreshWindows(); }
}

ReplicaWindow* MainWindow::duplicateReplica(ReplicaId id)
{
    if (!registry().window(id)) { return nullptr; }
    QList<WindowInfo> available;
    try { available = windowCatalog_->windows(); }
    catch (const NativeException&) {}
    auto* copy = replicaRestore_->duplicateReplica(id, available);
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
    return replicaController_.count();
}

QList<ReplicaWindow*> MainWindow::replicaWindows() const
{
    return replicaLifecycle_->orderedWindows();
}

QList<ReplicaRow*> MainWindow::replicaRows() const
{
    return replicaLifecycle_->orderedRows();
}

void MainWindow::onReplicasRemoved(const QList<ReplicaId>& ids)
{
    for (const auto id : ids) {
        suppressedWindowStates_.remove(id);
        if (!closing_) { regionCaptureController_->replicaClosed(id); }
    }
    if (closing_) { return; }
    refreshReplicaFilters();
    refreshReplicaGroups();
    refreshSummary();
    updateFlashAggregate();
    scheduleReplicaOverlapOrder();
    schedulePersistReplicas();
    refreshReplicaListSize();
    colorLogic_->refreshWindows();
}

void MainWindow::closeReplica(ReplicaId id)
{
    replicaLifecycle_->closeReplica(id);
}

void MainWindow::closeAllReplicas()
{
    replicaLifecycle_->closeAll();
}
