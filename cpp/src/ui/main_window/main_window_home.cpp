#include "ui/main_window.h"

#include <QLabel>
#include "features/region_preset/preset_service.h"
#include "ui/pages/home/home_page.h"
#include "ui/pages/home/home_controller.h"
#include "ui/replica_window.h"

QLabel* MainWindow::countLabel() const noexcept
{
    return homePage_->countLabel();
}

void MainWindow::refreshSummary()
{
    const auto count = replicaController_.count();
    homePage_->setReplicaCount(count);
    homeController_->setReplicaCount(count);
}

void MainWindow::refreshHomePage()
{
    homePage_->setOptions({
        .useGraphicsCapture = config_.useGraphicsCapture,
        .keepInTray = config_.keepInTray,
        .restoreWindowsWithGame = config_.restoreWindowsWithGame,
        .raiseReplicaOnClick = config_.raiseReplicaOnClick,
    });
    homeController_->refreshPresets();
}

QWidget* MainWindow::buildHomePage()
{
    homePage_ = new HomePage;
    homeController_ = new HomeController(*homePage_, presetWorkspace(config_), this);
    const auto refreshSampling = [this] {
        homePage_->setSamplingActive(statisticsCoordinator_->hasActiveSampling());
    };
    connect(statisticsCoordinator_, &StatisticsCoordinator::samplingChanged, this, refreshSampling);
    refreshSampling();
    auto& readback = gateway_.regionReadback();
    readback.setEnabled(config_.useGraphicsCapture);
    connect(homePage_, &HomePage::graphicsCaptureChanged, this, [this](bool enabled) {
        config_.useGraphicsCapture = enabled;
        gateway_.regionReadback().setEnabled(enabled);
        persistConfiguration();
    });
    connect(&readback, &RegionReadback::statusChanged, this,
        [this](quint64 generation, const QString& message) {
            if (generation == gateway_.regionReadback().generation()) {
                homePage_->setCaptureStatus(message);
            }
        }, Qt::QueuedConnection);
    connect(homePage_, &HomePage::createRequested, this, [this] { static_cast<void>(createReplica()); });
    connect(homeController_, &HomeController::closeAllRequested, this, &MainWindow::closeAllReplicas);
    connect(homeController_, &HomeController::snapshotRequested,
        &persistence_, &ConfigurationPersistenceCoordinator::collectReplicaConfigs);
    connect(homeController_, &HomeController::rebuildRequested, this, &MainWindow::rebuildReplicas);
    connect(homeController_, &HomeController::persistRequested, this, &MainWindow::persistConfiguration);
    connect(homePage_, &HomePage::keepInTrayChanged, this, [this](bool enabled) {
        config_.keepInTray = enabled;
        setupTray();
        persistConfiguration();
    });
    connect(homePage_, &HomePage::restoreWithGameChanged, this, [this](bool enabled) {
        config_.restoreWindowsWithGame = enabled;
        setupGameRestoreMonitoring();
        persistConfiguration();
    });
    connect(homePage_, &HomePage::raiseOnClickChanged, this, [this](bool enabled) {
        config_.raiseReplicaOnClick = enabled;
        for (auto* window : registry().windows()) { window->setRaiseOnClickEnabled(enabled); }
        applyRuntimePolicy();
        persistConfiguration();
    });
    return homePage_;
}
