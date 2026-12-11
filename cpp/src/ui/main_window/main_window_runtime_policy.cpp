#include "ui/main_window.h"
#include "runtime/window_color_logic_runtime.h"

#include <QStatusBar>
#include "ui/page_partition_page.h"
#include "ui/replica_window.h"

void MainWindow::setDesktopPetMode(DesktopPetMode mode)
{
    if (!isValidDesktopPetMode(mode) || runtimePolicy_.desktopPetMode == mode) { return; }
    const auto previous = runtimePolicy_.desktopPetMode;
    runtimePolicy_.desktopPetMode = mode;
    if (previous.showReplicas != mode.showReplicas) {
        applyRuntimePolicy();
    } else if (previous.monitorsRules() != mode.monitorsRules()
               || previous.executesRules() != mode.executesRules()
               || previous.allowsAutomaticActivation() != mode.allowsAutomaticActivation()) {
        // Reapplying saved visibility here could hide a popup still waiting for a click.
        windowColorLogicRuntime_->setMode(mode);
        for (auto* window : registry().windows()) {
            window->setDesktopPetMode(mode);
            window->setAutomaticActivationEnabled(runtimePolicy_.automaticActivation(
                config_.activateSourceOnColorLogicTrigger));
        }
    }
    if (previous.id != mode.id) {
        statusBar()->showMessage(QStringLiteral("已切换到%1。").arg(mode.name), 4000);
    }
}

void MainWindow::applyRuntimePolicy()
{
    windowColorLogicRuntime_->setMode(runtimePolicy_.desktopPetMode);
    if (pagePartitionPage_) {
        pagePartitionPage_->setFishModeSuppressed(runtimePolicy_.presentationSuppressed());
        pagePartitionPage_->setCaptureOverlaySuppressed(runtimePolicy_.regionCapture);
    }
    const bool suppressed = runtimePolicy_.presentationSuppressed() || runtimePolicy_.regionCapture;
    for (auto* window : registry().windows()) {
        const auto id = window->replicaId();
        if (suppressed && !suppressedWindowStates_.contains(id)) {
            suppressedWindowStates_.insert(id, window->windowState());
        }
        window->setPresentationSuppressed(suppressed);
        window->setDesktopPetMode(runtimePolicy_.desktopPetMode);
        window->setAutomaticActivationEnabled(runtimePolicy_.automaticActivation(
            config_.activateSourceOnColorLogicTrigger));
        if (!suppressed && suppressedWindowStates_.contains(id)) {
            window->setWindowState(suppressedWindowStates_.take(id));
        }
        if (runtimePolicy_.replicaVisible(replicaController_.desiredConfig(id).visible)) {
            window->show();
        } else {
            window->hide();
        }
    }
    scheduleReplicaOverlapOrder();
}
