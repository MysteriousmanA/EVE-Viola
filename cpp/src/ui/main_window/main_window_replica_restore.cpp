#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"

#include <QTimer>

#include "platform/window_catalog.h"
#include "ui/replica_restore_coordinator.h"

void MainWindow::rebuildReplicas()
{
    replicaRestore_->restoreWorkspace(*statisticsCoordinator_, true);
    colorLogic_->refreshBindings();
    schedulePersistReplicas();
    refreshReplicaFilters();
    refreshReplicaGroups();
}

void MainWindow::setupGameRestoreMonitoring()
{
    windowCatalog_->setMonitoring(config_.restoreWindowsWithGame
        || config_.pagePartition.needsEveMonitoring() || !config_.logicBindings.isEmpty());
    if (config_.restoreWindowsWithGame) {
        QTimer::singleShot(0, replicaRestore_.get(), &ReplicaRestoreCoordinator::restorePending);
    }
}
