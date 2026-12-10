#include "ui/main_window.h"
#include "app/activation_coordinator.h"
#include "runtime/window_color_logic_runtime.h"
#include "ui/logic_binding_runtime.h"
#include "ui/replica_row.h"
#include "ui/replica_restore_coordinator.h"

#include <utility>

#include <QCoreApplication>

#include "config/startup_config.h"
#include "features/quick_switch/quick_switch_service.h"
#include "features/desktop_pet/desktop_pet_settings_store.h"
#include "platform/qt_audio_channel.h"
#include "platform/window_catalog.h"
#include "runtime/window_activation_diagnostics.h"
#include "ui/pages/home/home_page.h"
#include "ui/pages/replica_list/replica_list_page.h"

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
    , gateway_(gateway)
    , activation_(std::make_unique<ActivationCoordinator>(
        [&gateway](std::uintptr_t hwnd) { return gateway.activateWindow(hwnd); },
        ActivationCoordinator::Clock{}, windowActivationDiagnostics()))
    , configStore_(std::move(configDirectory))
{
    statisticsCoordinator_ = new StatisticsCoordinator(
        gateway_.statisticsCaptureFunction(), gateway_.frameCaptureFunction(), this);
    connect(statisticsCoordinator_, &StatisticsCoordinator::samplingChanged, this,
        [this](ReplicaId id, bool active) {
            if (auto* row = rows_.value(id)) { row->setSamplingActive(active); }
        });
    audioFeedbackManager_ = new AudioFeedbackManager(createQtAudioChannel, this);
    windowColorLogicRuntime_ = new WindowColorLogicRuntime(*audioFeedbackManager_, this);
    logicBindingRuntime_ = new LogicBindingRuntime(*windowColorLogicRuntime_, this);

    QString loadError;
    const bool loaded = configStore_.load(config_, &loadError);
    configurationWritable_ = loaded;
    if (loaded) {
        prepareStartupConfig(config_);
    }
    const auto petSettings = DesktopPetSettingsStore(configStore_.directoryPath()).load();
    runtimePolicy_.desktopPetMode = desktopPetModesFromSettings(petSettings.settings).activeMode();
    windowColorLogicRuntime_->setMode(runtimePolicy_.desktopPetMode);
    quickSwitchService_ = std::make_unique<QuickSwitchService>(*activation_, this);
    windowCatalog_ = &gateway_.windowCatalog();
    replicaRestore_ = std::make_unique<ReplicaRestoreCoordinator>(
        *windowCatalog_, config_, replicaController_, windows_, rows_, *this,
        [this](const QList<WindowInfo>& sources) { return createReplica(sources); });
    connect(replicaRestore_.get(), &ReplicaRestoreCoordinator::replicasRestored,
        this, &MainWindow::refreshColorLogicWindows);
    connect(replicaRestore_.get(), &ReplicaRestoreCoordinator::workspaceRestored,
        this, &MainWindow::refreshSummary);
    connect(replicaRestore_.get(), &ReplicaRestoreCoordinator::bindingsApplied, this, [this] {
        refreshReplicaPresetSettings(false);
        refreshReplicaFilters();
        refreshReplicaGroups();
    });
    initializeAccountSwitchController();
    initializeRegionCaptureController();
    connectWindowCatalogSignals();
    connectStatisticsShutdown();
    connectQuickSwitchSignals();
    buildWindowLayout();
    refreshConfigurationPages();
    refreshPresetBars();
    homePage_->setConfig(config_);
    replicaListPage_->setSizeLocked(config_.lockReplicaSize);
    setupTray();

    initializePersistenceTimer();
    initializeReplicaOverlapOrder();
    setupGameRestoreMonitoring();
    setupPagePartitionEveMonitoring();

    const auto configuredReplicas = config_.replicas;
    replicaRestore_->restoreWorkspace(persistTimer_, *statisticsCoordinator_);
    refreshLogicBindings();
    if (config_.replicas != configuredReplicas) { schedulePersistReplicas(); }
    applyRuntimePolicy();
    startQuickSwitch();
    if (!loaded) {
        showConfigurationLoadWarning(loadError);
    }
    restoreWindowPlacement();
}
