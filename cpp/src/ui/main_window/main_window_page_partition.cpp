#include "ui/main_window.h"

#include "ui/page_partition_page.h"
#include "platform/frontmost_window_monitor.h"
#include "platform/window_catalog.h"

QWidget* MainWindow::buildPagePartitionPage()
{
    pagePartitionPage_ = new PagePartitionPage;
    pagePartitionPage_->setFishModeSuppressed(runtimePolicy_.presentationSuppressed());
    pagePartitionPage_->setPartitionConfig(config_.pagePartition);
    connect(
        pagePartitionPage_, &PagePartitionPage::configurationChanged,
        this, [this] {
            const bool wasMonitoringEve = config_.pagePartition.needsEveMonitoring();
            config_.pagePartition = pagePartitionPage_->partitionConfig();
            if (wasMonitoringEve != config_.pagePartition.needsEveMonitoring()) {
                setupPagePartitionEveMonitoring();
            }
            persistConfiguration();
        });
    return pagePartitionPage_;
}

void MainWindow::setupPagePartitionEveMonitoring()
{
    windowCatalog_->setMonitoring(config_.restoreWindowsWithGame
        || config_.pagePartition.needsEveMonitoring() || !config_.logicBindings.isEmpty());
    refreshPagePartitionWindows();
}

void MainWindow::refreshPagePartitionWindows()
{
    if (!pagePartitionPage_) {
        return;
    }
    QList<WindowInfo> available;
    if (config_.pagePartition.needsEveMonitoring()) {
        try {
            available = windowCatalog_->windows();
        } catch (const NativeException&) {
            // Keep tracking the last verified clients until the catalog recovers.
            return;
        }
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
