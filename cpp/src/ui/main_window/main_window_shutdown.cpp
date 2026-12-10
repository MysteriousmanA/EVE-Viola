#include "ui/main_window.h"
#include "ui/replica_restore_coordinator.h"
#include "app/activation_coordinator.h"
#include "runtime/window_color_logic_runtime.h"
#include "ui/logic_binding_runtime.h"

#include <cstdlib>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QStatusBar>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTimer>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include "features/quick_switch/quick_switch_service.h"
#include "platform/window_catalog.h"
#include "ui/account_switch_controller.h"
#include "ui/region_capture_controller.h"

void MainWindow::connectStatisticsShutdown()
{
    connect(statisticsCoordinator_, &StatisticsCoordinator::idle, this, [this] {
        if (closing_) { QTimer::singleShot(0, this, &QWidget::close); }
    });
}

MainWindow::~MainWindow()
{
    windowCatalog_->setMonitoring(false);
    logicBindingRuntime_->stop();
    windowColorLogicRuntime_->stop();
    closing_ = true;
    replicaRestore_->stop();
    regionCaptureController_->cancelScreenRegionCapture();
    accountSwitchController_->stop();
    if (quickSwitchService_ != nullptr) {
        quickSwitchService_->stop();
    }
    replicaController_.closeAll();
    windows_.clear();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    saveWindowPlacement();
    regionCaptureController_->cancelScreenRegionCapture();
    if (config_.keepInTray && trayIcon_ != nullptr && trayIcon_->isVisible()
        && !quitRequested_) {
        hide();
        event->ignore();
        return;
    }
    if (!closing_) {
        logicBindingRuntime_->stop();
        windowColorLogicRuntime_->stop();
        closing_ = true;
        replicaRestore_->stop();
        mainTabs_->setEnabled(false);
        persistConfiguration();
        accountSwitchController_->stop();
        quickSwitchService_->stop();
        windowCatalog_->setMonitoring(false);
        statisticsCoordinator_->stop();
    }
    if (!statisticsCoordinator_->isIdle()) {
        statusBar()->showMessage(QStringLiteral("正在结束后台截图，完成后退出……"));
        event->ignore();
        return;
    }
    replicaController_.closeAll();
    windows_.clear();
    replicaController_.clear();
    refreshSummary();
    event->accept();
    if (quitRequested_) { QTimer::singleShot(0, QCoreApplication::instance(), &QCoreApplication::quit); }
}

void MainWindow::requestQuit()
{
    quitRequested_ = true;
    if (trayIcon_ != nullptr) {
        trayIcon_->hide();
    }
    close();
}

void MainWindow::forceQuit()
{
#ifdef Q_OS_WIN
    // Even DLL teardown can wait on locks held by a stuck capture thread.
    TerminateProcess(GetCurrentProcess(), EXIT_SUCCESS);
#endif
    std::_Exit(EXIT_SUCCESS);
}
