#include "ui/main_window.h"
#include "runtime/window_color_logic_runtime.h"

#include <QStatusBar>
#include "ui/page_partition_page.h"
#include "ui/replica_window.h"

void MainWindow::setDesktopPetMode(DesktopPetMode mode)
{
    if (!isValidDesktopPetMode(mode) || services_.policy.desktopPetMode == mode) { return; }
    const auto previous = services_.policy.desktopPetMode;
    services_.policy.desktopPetMode = mode;
    if (previous.showReplicas != mode.showReplicas) {
        applyRuntimePolicy();
    } else if (previous.monitorsRules() != mode.monitorsRules()
               || previous.executesRules() != mode.executesRules()
               || previous.allowsAutomaticActivation() != mode.allowsAutomaticActivation()) {
        // Reapplying saved visibility here could hide a popup still waiting for a click.
        services_.colorRuntime.setMode(mode);
        for (auto* window : registry().windows()) {
            window->setDesktopPetMode(mode);
            window->setAutomaticActivationEnabled(services_.policy.automaticActivation(
                services_.config.activateSourceOnColorLogicTrigger));
        }
    }
    if (previous.id != mode.id) {
        statusBar()->showMessage(QStringLiteral("已切换到%1。").arg(mode.name), 4000);
    }
}

void MainWindow::applyRuntimePolicy()
{
    services_.colorRuntime.setMode(services_.policy.desktopPetMode);
    if (pagePartitionPage_) {
        pagePartitionPage_->setFishModeSuppressed(services_.policy.presentationSuppressed());
        pagePartitionPage_->setCaptureOverlaySuppressed(services_.policy.regionCapture);
    }
    const bool suppressed = services_.policy.presentationSuppressed() || services_.policy.regionCapture;
    for (auto* window : registry().windows()) {
        const auto id = window->replicaId();
        if (suppressed && !suppressedWindowStates_.contains(id)) {
            suppressedWindowStates_.insert(id, window->windowState());
        }
        window->setPresentationSuppressed(suppressed);
        window->setDesktopPetMode(services_.policy.desktopPetMode);
        window->setAutomaticActivationEnabled(services_.policy.automaticActivation(
            services_.config.activateSourceOnColorLogicTrigger));
        if (!suppressed && suppressedWindowStates_.contains(id)) {
            window->setWindowState(suppressedWindowStates_.take(id));
        }
        if (services_.policy.replicaVisible(services_.replicas.desiredConfig(id).visible)) {
            window->show();
        } else {
            window->hide();
        }
    }
    scheduleReplicaOverlapOrder();
}
