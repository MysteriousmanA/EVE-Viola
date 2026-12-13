#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"

#include <QTimer>

#include "platform/window_catalog.h"
#include "ui/replica_restore_coordinator.h"

void MainWindow::rebuildReplicas()
{
    services_.restoreWorkspace(true);
    schedulePersistReplicas();
    refreshReplicaFilters();
    refreshReplicaGroups();
}

void MainWindow::setupGameRestoreMonitoring()
{
    services_.catalog.setMonitoring(services_.config.restoreWindowsWithGame
        || services_.config.pagePartition.needsEveMonitoring() || !services_.config.logicBindings.isEmpty());
    if (services_.config.restoreWindowsWithGame) {
        QTimer::singleShot(0, this, [this] {
            if (!shutdown_.closing() && services_.config.restoreWindowsWithGame) {
                applyWindowSnapshot(services_.catalog.snapshot());
            }
        });
    }
}
