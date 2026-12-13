#include "ui/main_window.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QStatusBar>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTimer>

void MainWindow::connectStatisticsShutdown()
{
    connect(&services_.statistics, &StatisticsCoordinator::idle, this, [this] {
        if (!shutdown_.waitingForCapture()) { return; }
        QTimer::singleShot(0, this, [this] {
            if (shutdown_.waitingForCapture()) { close(); }
        });
    });
}

MainWindow::~MainWindow()
{
    shutdown_.dispose();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    saveWindowPlacement();
    const bool trayVisible = trayIcon_ && trayIcon_->isVisible();
    const auto result = shutdown_.close(trayVisible, [this] { mainTabs_->setEnabled(false); });
    switch (result) {
    case ApplicationShutdown::Result::Hide:
        hide();
        event->ignore();
        return;
    case ApplicationShutdown::Result::Busy:
        event->ignore();
        return;
    case ApplicationShutdown::Result::WaitingForCapture:
        statusBar()->showMessage(QStringLiteral("正在结束后台截图，完成后退出……"));
        event->ignore();
        return;
    case ApplicationShutdown::Result::Closed:
        refreshSummary();
        event->accept();
        if (shutdown_.quitRequested()) {
            QTimer::singleShot(0, QCoreApplication::instance(), &QCoreApplication::quit);
        }
        return;
    }
}

void MainWindow::requestQuit()
{
    shutdown_.requestQuit();
    if (trayIcon_ != nullptr) {
        trayIcon_->hide();
    }
    close();
}
