#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"

#include <QJsonObject>
#include "app/activation_coordinator.h"
#include "runtime/runtime_logger.h"
#include "features/quick_switch/quick_switch_service.h"
#include "platform/window_catalog.h"
#include "ui/account_switch_controller.h"
#include "runtime/window_color_logic_runtime.h"
#include "ui/pages/quick_switch/quick_switch_controller.h"
#include "ui/replica_window.h"

void MainWindow::initializeAccountSwitchController()
{
    accountSwitchController_ = new AccountSwitchController(
        [this](std::uintptr_t hwnd) { return gateway_.activateWindow(hwnd); },
        [this](quintptr hwnd) { return quickSwitchService_->isForegroundWindow(hwnd); },
        [this](quint64 session) { return quickSwitchService_->isTriggerSwitchHoldActive(session); },
        *windowCatalog_, config_.quickSwitch, this);
    connect(windowColorLogicRuntime_, &WindowColorLogicRuntime::accountTriggersChanged,
        accountSwitchController_, &AccountSwitchController::setAccountTriggers);
}

void MainWindow::connectQuickSwitchSignals()
{
    connect(quickSwitchService_.get(), &QuickSwitchService::logicShortcutPressed,
        colorLogic_.get(), &ColorLogicCoordinator::applyShortcut);
    connect(
        quickSwitchService_.get(), &QuickSwitchService::switchRequested,
        accountSwitchController_, &AccountSwitchController::switchEveClient);
    connect(
        quickSwitchService_.get(), &QuickSwitchService::triggerSwitchHoldStarted,
        accountSwitchController_, &AccountSwitchController::beginTriggerSwitchHold);
    connect(
        quickSwitchService_.get(), &QuickSwitchService::triggerSwitchHoldEnded,
        accountSwitchController_, &AccountSwitchController::endTriggerSwitchHold);
    connect(
        quickSwitchService_.get(), &QuickSwitchService::hookError,
        this, [this](const QString& message) {
            RuntimeLogger::writeEvent(
                QStringLiteral("quick_switch_hook_failed"),
                QJsonObject{{QStringLiteral("message"), message}});
        });
}

void MainWindow::startQuickSwitch()
{
    quickSwitchService_->start(
        config_.quickSwitch.previousClientKeys,
        config_.quickSwitch.nextClientKeys,
        config_.quickSwitch.triggerSwitchKey);
}

void MainWindow::connectQuickSwitchPages(QuickSwitchPage& switching, QuickFunctionKeysPage& functions)
{
    quickSwitchController_ = new QuickSwitchController(
        switching, functions,
        QuickSwitchSettings{config_.quickSwitch, config_.colorRules, config_.activateSourceOnColorLogicTrigger,
                            config_.automaticActivationCooldownMs, config_.automaticActivationMouseQuietPeriodMs},
        *quickSwitchService_, *windowCatalog_, *accountSwitchController_);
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
        activation_->setAutomaticActivationMouseQuietPeriodMs(milliseconds);
    });
}
