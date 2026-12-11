#include "ui/main_window.h"
#include "app/activation_coordinator.h"
#include "runtime/window_color_logic_runtime.h"
#include "ui/color_logic_coordinator.h"
#include "ui/pages/quick_switch/quick_switch_controller.h"
#include "ui/replica_row.h"
#include "ui/replica_lifecycle_coordinator.h"
#include "ui/replica_window.h"
#include "ui/replica_restore_coordinator.h"

#include <utility>

#include <QCoreApplication>

#include "features/quick_switch/quick_switch_service.h"
#include "features/desktop_pet/desktop_pet_settings_store.h"
#include "platform/qt_audio_channel.h"
#include "platform/window_catalog.h"
#include "runtime/window_activation_diagnostics.h"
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
    , persistence_(std::move(configDirectory), config_, replicaController_)
{
    statisticsCoordinator_ = new StatisticsCoordinator(
        gateway_.statisticsCaptureFunction(), gateway_.frameCaptureFunction(), this);
    audioFeedbackManager_ = new AudioFeedbackManager(createQtAudioChannel, this);
    windowColorLogicRuntime_ = new WindowColorLogicRuntime(*audioFeedbackManager_, this);

    QString loadError;
    connectPersistenceWarnings();
    const bool loaded = persistence_.load(&loadError);
    const auto petSettings = DesktopPetSettingsStore(persistence_.directoryPath()).load();
    runtimePolicy_.desktopPetMode = desktopPetModesFromSettings(petSettings.settings).activeMode();
    windowColorLogicRuntime_->setMode(runtimePolicy_.desktopPetMode);
    quickSwitchService_ = std::make_unique<QuickSwitchService>(*activation_, this);
    windowCatalog_ = &gateway_.windowCatalog();
    replicaLifecycle_ = std::make_unique<ReplicaLifecycleCoordinator>(replicaController_,
        makeReplicaWindowServices(gateway_, *statisticsCoordinator_), *activation_, *audioFeedbackManager_);
    connect(replicaLifecycle_.get(), &ReplicaLifecycleCoordinator::replicaCreated,
        this, &MainWindow::presentReplica);
    connect(replicaLifecycle_.get(), &ReplicaLifecycleCoordinator::replicasRemoved,
        this, &MainWindow::onReplicasRemoved);
    connect(statisticsCoordinator_, &StatisticsCoordinator::samplingChanged, this,
        [this](ReplicaId id, bool active) {
            if (auto* row = registry().row(id)) { row->setSamplingActive(active); }
        });
    replicaRestore_ = std::make_unique<ReplicaRestoreCoordinator>(
        ReplicaRestoreCoordinator::Settings{
            config_.replicas, config_.logicBindings, config_.colorRules, config_.regionPresets,
            config_.colorTolerances, config_.lockedReplicaSizeIds, config_.restoreWindowsWithGame},
        replicaController_, *replicaLifecycle_, *this);
    colorLogic_ = std::make_unique<ColorLogicCoordinator>(
        ColorLogicCoordinator::Settings{config_.colorRules, config_.nextColorRuleNumber,
            config_.logicBindings, config_.regionPresets, config_.colorTolerances},
        *windowCatalog_, replicaController_, *replicaRestore_, registry(),
        *windowColorLogicRuntime_, this);
    connect(colorLogic_.get(), &ColorLogicCoordinator::persistRequested,
        this, &MainWindow::persistConfiguration);
    connect(colorLogic_.get(), &ColorLogicCoordinator::bindingsEdited, this, [this] {
        schedulePersistReplicas();
        setupGameRestoreMonitoring();
    });
    connect(colorLogic_.get(), &ColorLogicCoordinator::rulesChanged, this,
        [this] { quickSwitchController_->refreshLogicRules(); });
    connect(replicaRestore_.get(), &ReplicaRestoreCoordinator::replicasRestored,
        colorLogic_.get(), &ColorLogicCoordinator::refreshReplicaTargets);
    connect(replicaRestore_.get(), &ReplicaRestoreCoordinator::aboutToRestoreReplicas,
        &persistence_, &ConfigurationPersistenceCoordinator::cancelPending);
    connect(replicaRestore_.get(), &ReplicaRestoreCoordinator::workspaceRestored,
        this, &MainWindow::refreshSummary);
    connect(replicaRestore_.get(), &ReplicaRestoreCoordinator::deferredBindingsRestored,
        this, &MainWindow::schedulePersistReplicas);
    connect(replicaRestore_.get(), &ReplicaRestoreCoordinator::bindingsApplied, this, [this] {
        colorLogic_->refreshReplicaPresetSettings(false);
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
    replicaListPage_->setSizeLocked(config_.lockReplicaSize);
    setupTray();

    initializeReplicaOverlapOrder();
    setupGameRestoreMonitoring();
    setupPagePartitionEveMonitoring();

    const auto configuredReplicas = config_.replicas;
    restoreWorkspace(false);
    if (config_.replicas != configuredReplicas) { schedulePersistReplicas(); }
    applyRuntimePolicy();
    startQuickSwitch();
    if (!loaded) {
        showConfigurationLoadWarning(loadError);
    }
    restoreWindowPlacement();
}
