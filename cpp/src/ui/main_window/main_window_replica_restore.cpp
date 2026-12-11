#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"

#include <QTimer>

#include "platform/window_catalog.h"
#include "ui/replica_restore_coordinator.h"

void MainWindow::restoreWorkspace(bool rebuild)
{
    const auto snapshot = windowCatalog_->snapshot();
    replicaRestore_->restoreWorkspace(*statisticsCoordinator_, snapshot, rebuild);
    colorLogic_->applySnapshot(snapshot, true);
}

void MainWindow::rebuildReplicas()
{
    restoreWorkspace(true);
    schedulePersistReplicas();
    refreshReplicaFilters();
    refreshReplicaGroups();
}

void MainWindow::setupGameRestoreMonitoring()
{
    windowCatalog_->setMonitoring(config_.restoreWindowsWithGame
        || config_.pagePartition.needsEveMonitoring() || !config_.logicBindings.isEmpty());
    if (config_.restoreWindowsWithGame) {
        QTimer::singleShot(0, this, [this] {
            if (!closing_ && config_.restoreWindowsWithGame) {
                applyWindowSnapshot(windowCatalog_->snapshot());
            }
        });
    }
}
