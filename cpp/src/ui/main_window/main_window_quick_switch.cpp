#include "ui/main_window.h"
#include "ui/pages/quick_switch/quick_switch_controller.h"
#include "ui/replica_window.h"

void MainWindow::connectQuickSwitchPages(QuickSwitchPage& switching, QuickFunctionKeysPage& functions)
{
    auto& config = services_.config;
    quickSwitchController_ = new QuickSwitchController(
        switching, functions,
        QuickSwitchSettings{config.quickSwitch, config.colorRules, config.activateSourceOnColorLogicTrigger,
                            config.automaticActivationCooldownMs, config.automaticActivationMouseQuietPeriodMs},
        services_.shortcuts, services_.catalog, services_.accounts);
    connect(quickSwitchController_, &QuickSwitchController::persistRequested, this, &MainWindow::persistConfiguration);
    connect(quickSwitchController_, &QuickSwitchController::automaticActivationChanged,
        this, &MainWindow::applyRuntimePolicy);
    connect(quickSwitchController_, &QuickSwitchController::cooldownChanged, this, [this](int milliseconds) {
        for (auto* window : registry().windows()) {
            window->setAutomaticActivationCooldownMs(milliseconds);
        }
        applyRuntimePolicy();
    });
    connect(quickSwitchController_, &QuickSwitchController::mouseQuietPeriodChanged, this, [this](int milliseconds) {
        services_.activation.setAutomaticActivationMouseQuietPeriodMs(milliseconds);
    });
}
