#include "ui/main_window.h"

#include "ui/page_partition_page.h"
#include "platform/frontmost_window_monitor.h"
#include "platform/window_catalog.h"

QWidget* MainWindow::buildPagePartitionPage()
{
    pagePartitionPage_ = new PagePartitionPage;
    pagePartitionPage_->setFishModeSuppressed(services_.policy.presentationSuppressed());
    pagePartitionPage_->setPartitionConfig(services_.config.pagePartition);
    connect(
        pagePartitionPage_, &PagePartitionPage::configurationChanged,
        this, [this] {
            const bool wasMonitoringEve = services_.config.pagePartition.needsEveMonitoring();
            services_.config.pagePartition = pagePartitionPage_->partitionConfig();
            if (wasMonitoringEve != services_.config.pagePartition.needsEveMonitoring()) {
                setupPagePartitionEveMonitoring();
            }
            persistConfiguration();
        });
    return pagePartitionPage_;
}

void MainWindow::setupPagePartitionEveMonitoring()
{
    services_.catalog.setMonitoring(services_.config.restoreWindowsWithGame
        || services_.config.pagePartition.needsEveMonitoring() || !services_.config.logicBindings.isEmpty());
    refreshPagePartitionWindows(services_.config.pagePartition.needsEveMonitoring()
        ? services_.catalog.snapshot() : WindowSnapshot{});
}

void MainWindow::refreshPagePartitionWindows(const WindowSnapshot& snapshot)
{
    if (!pagePartitionPage_) {
        return;
    }
    QList<WindowInfo> available;
    if (services_.config.pagePartition.needsEveMonitoring()) {
        if (!snapshot.available) { return; }
        available = snapshot.windows;
    }
    if (available.isEmpty()) {
        delete partitionWindowMonitor_;
        partitionWindowMonitor_ = nullptr;
        pagePartitionPage_->setFrontmostEveScreens({});
        return;
    }
    if (!partitionWindowMonitor_) {
        partitionWindowMonitor_ = new FrontmostWindowMonitor(this);
        connect(partitionWindowMonitor_, &FrontmostWindowMonitor::frontmostEveScreensChanged,
            pagePartitionPage_, &PagePartitionPage::setFrontmostEveScreens);
    }
    partitionWindowMonitor_->setEveWindows(available);
}
