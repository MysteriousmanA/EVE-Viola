#include "ui/main_window.h"

#include <QTimer>

#include "platform/window_catalog.h"
#include "ui/replica_restore_coordinator.h"

void MainWindow::rebuildReplicas()
{
    replicaRestore_->restoreWorkspace(persistTimer_, *statisticsCoordinator_, true);
    refreshLogicBindings();
    schedulePersistReplicas();
    refreshReplicaFilters();
    refreshReplicaGroups();
}

void MainWindow::setupGameRestoreMonitoring()
{
    windowCatalog_->setMonitoring(config_.restoreWindowsWithGame
        || config_.pagePartition.onlyShowWhenEveDetected || !config_.logicBindings.isEmpty());
    if (config_.restoreWindowsWithGame) {
        QTimer::singleShot(0, replicaRestore_.get(), &ReplicaRestoreCoordinator::restorePending);
    }
}
