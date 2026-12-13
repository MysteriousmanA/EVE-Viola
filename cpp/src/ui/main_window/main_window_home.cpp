#include "ui/main_window.h"

#include <QLabel>
#include "features/region_preset/preset_service.h"
#include "ui/pages/home/home_page.h"
#include "ui/pages/home/home_controller.h"
#include "ui/theme.h"
#include "ui/replica_window.h"

QLabel* MainWindow::countLabel() const noexcept
{
    return homePage_->countLabel();
}

void MainWindow::refreshSummary()
{
    const auto count = services_.replicas.count();
    homePage_->setReplicaCount(count);
    homeController_->setReplicaCount(count);
}

void MainWindow::refreshHomePage()
{
    homePage_->setOptions({
        .useGraphicsCapture = services_.config.useGraphicsCapture,
        .keepInTray = services_.config.keepInTray,
        .restoreWindowsWithGame = services_.config.restoreWindowsWithGame,
        .raiseReplicaOnClick = services_.config.raiseReplicaOnClick,
        .theme = services_.config.theme,
    });
    homeController_->refreshPresets();
}

QWidget* MainWindow::buildHomePage()
{
    homePage_ = new HomePage;
    connect(homePage_, &HomePage::themeChanged, this, [this](AppTheme theme) {
        services_.config.theme = theme;
        applyAppTheme(theme);
        persistConfiguration();
    });
    homeController_ = new HomeController(*homePage_, presetWorkspace(services_.config), this);
    const auto refreshSampling = [this] {
        homePage_->setSamplingActive(services_.statistics.hasActiveSampling());
    };
    connect(&services_.statistics, &StatisticsCoordinator::samplingChanged, this, refreshSampling);
    refreshSampling();
    auto& readback = services_.gateway.regionReadback();
    readback.setEnabled(services_.config.useGraphicsCapture);
    connect(homePage_, &HomePage::graphicsCaptureChanged, this, [this](bool enabled) {
        services_.config.useGraphicsCapture = enabled;
        services_.gateway.regionReadback().setEnabled(enabled);
        persistConfiguration();
    });
    connect(&readback, &RegionReadback::statusChanged, this,
        [this](quint64 generation, const QString& message) {
            if (generation == services_.gateway.regionReadback().generation()) {
                homePage_->setCaptureStatus(message);
            }
        }, Qt::QueuedConnection);
    connect(homePage_, &HomePage::createRequested, this, [this] { static_cast<void>(createReplica()); });
    connect(homeController_, &HomeController::closeAllRequested, this, &MainWindow::closeAllReplicas);
    connect(homeController_, &HomeController::snapshotRequested,
        &services_.persistence, &ConfigurationPersistenceCoordinator::collectReplicaConfigs);
    connect(homeController_, &HomeController::rebuildRequested, this, &MainWindow::rebuildReplicas);
    connect(homeController_, &HomeController::persistRequested, this, &MainWindow::persistConfiguration);
    connect(homePage_, &HomePage::keepInTrayChanged, this, [this](bool enabled) {
        services_.config.keepInTray = enabled;
        setupTray();
        persistConfiguration();
    });
    connect(homePage_, &HomePage::restoreWithGameChanged, this, [this](bool enabled) {
        services_.config.restoreWindowsWithGame = enabled;
        setupGameRestoreMonitoring();
        persistConfiguration();
    });
    connect(homePage_, &HomePage::raiseOnClickChanged, this, [this](bool enabled) {
        services_.config.raiseReplicaOnClick = enabled;
        for (auto* window : registry().windows()) { window->setRaiseOnClickEnabled(enabled); }
        applyRuntimePolicy();
        persistConfiguration();
    });
    return homePage_;
}
