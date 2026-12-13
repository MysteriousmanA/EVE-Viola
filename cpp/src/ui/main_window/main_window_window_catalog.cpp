#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"
#include "ui/replica_restore_coordinator.h"

#include <QJsonObject>
#include "runtime/runtime_logger.h"
#include "platform/window_catalog.h"

void MainWindow::connectWindowCatalogSignals()
{
    connect(&services_.catalog, &WindowCatalog::refreshed, this, &MainWindow::applyWindowSnapshot);
    connect(&services_.catalog, &WindowCatalog::refreshFailed, this, [](const QString& message) {
        RuntimeLogger::writeEvent(QStringLiteral("window_catalog_failed"),
            QJsonObject{{QStringLiteral("reason"), message}});
    });
}

void MainWindow::applyWindowSnapshot(const WindowSnapshot& snapshot)
{
    if (shutdown_.closing() || services_.restore.inProgress()) { return; }
    refreshPagePartitionWindows(snapshot);
    if (snapshot.available) { services_.restore.restorePending(snapshot.windows); }
    services_.colorLogic.applySnapshot(snapshot);
}
