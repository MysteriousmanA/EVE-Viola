#include "ui/main_window.h"

#include <utility>
#include <QCoreApplication>
#include <QStatusBar>

#include "app/application_startup.h"
#include "ui/pages/quick_switch/quick_switch_controller.h"
#include "ui/pages/replica_list/replica_list_page.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

namespace {

QString defaultConfigDirectory()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/cache");
}

} // namespace

MainWindow::MainWindow(NativeGateway& gateway, QWidget* parent)
    : MainWindow(gateway, defaultConfigDirectory(), parent)
{
}

MainWindow::MainWindow(NativeGateway& gateway, QString configDirectory, QWidget* parent)
    : QMainWindow(parent)
    , services_(gateway, std::move(configDirectory), *this,
          [this](const QString& message, int timeout) { statusBar()->showMessage(message, timeout); },
          [this] { applyRuntimePolicy(); })
    , shutdown_(services_)
{
    connectPersistenceWarnings();
    const auto warning = startApplication(services_,
        [this] { prepareWindow(); }, [this] { applyRuntimePolicy(); });
    if (warning) { showConfigurationLoadWarning(*warning); }
    restoreWindowPlacement();
}

void MainWindow::prepareWindow()
{
    connect(&services_.workspace, &ReplicaLifecycleCoordinator::replicaCreated,
        this, &MainWindow::presentReplica);
    connect(&services_.workspace, &ReplicaLifecycleCoordinator::replicasRemoved,
        this, &MainWindow::onReplicasRemoved);
    connect(&services_.statistics, &StatisticsCoordinator::samplingChanged, this,
        [this](ReplicaId id, bool active) {
            if (auto* row = registry().row(id)) { row->setSamplingActive(active); }
        });
    connect(&services_.colorLogic, &ColorLogicCoordinator::persistRequested,
        this, &MainWindow::persistConfiguration);
    connect(&services_.colorLogic, &ColorLogicCoordinator::bindingsEdited, this, [this] {
        schedulePersistReplicas();
        setupGameRestoreMonitoring();
    });
    connect(&services_.colorLogic, &ColorLogicCoordinator::rulesChanged, this,
        [this] { quickSwitchController_->refreshLogicRules(); });
    connect(&services_.restore, &ReplicaRestoreCoordinator::workspaceRestored,
        this, &MainWindow::refreshSummary);
    connect(&services_.restore, &ReplicaRestoreCoordinator::deferredBindingsRestored,
        this, &MainWindow::schedulePersistReplicas);
    connect(&services_.restore, &ReplicaRestoreCoordinator::bindingsApplied, this, [this] {
        services_.colorLogic.refreshReplicaPresetSettings(false);
        refreshReplicaFilters();
        refreshReplicaGroups();
    });
    connectWindowCatalogSignals();
    connectStatisticsShutdown();
    buildWindowLayout();
    refreshConfigurationPages();
    replicaListPage_->setSizeLocked(services_.config.lockReplicaSize);
    setupTray();

    initializeReplicaOverlapOrder();
    setupGameRestoreMonitoring();
    setupPagePartitionEveMonitoring();
}
