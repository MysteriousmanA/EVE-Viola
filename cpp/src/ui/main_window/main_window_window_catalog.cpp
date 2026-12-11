#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"
#include "ui/replica_restore_coordinator.h"

#include <QJsonObject>
#include "runtime/runtime_logger.h"
#include "platform/window_catalog.h"

void MainWindow::connectWindowCatalogSignals()
{
    connect(windowCatalog_, &WindowCatalog::refreshed, this, &MainWindow::applyWindowSnapshot);
    connect(windowCatalog_, &WindowCatalog::refreshFailed, this, [](const QString& message) {
        RuntimeLogger::writeEvent(QStringLiteral("window_catalog_failed"),
            QJsonObject{{QStringLiteral("reason"), message}});
    });
}

void MainWindow::applyWindowSnapshot(const WindowSnapshot& snapshot)
{
    if (closing_ || replicaRestore_->inProgress()) { return; }
    refreshPagePartitionWindows(snapshot);
    if (snapshot.available) { replicaRestore_->restorePending(snapshot.windows); }
    colorLogic_->applySnapshot(snapshot);
}
