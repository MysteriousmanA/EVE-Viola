#include "ui/pages/quick_switch/quick_switch_controller.h"
#include "ui/pages/quick_switch/quick_switch_page.h"
#include "ui/pages/quick_switch/quick_function_keys_page.h"
#include "ui/account_switch_controller.h"
#include "config/config_types.h"
#include "config/config_validation.h"
#include "features/quick_switch/quick_switch_service.h"
#include "platform/window_catalog.h"
#include "runtime/runtime_logger.h"
#include <exception>
#include <QJsonObject>
#include <QSet>

QuickSwitchController::QuickSwitchController(QuickSwitchPage &page, QuickFunctionKeysPage &functions,
                                             QuickSwitchSettings config, QuickSwitchService &service,
                                             WindowCatalog &catalog, AccountSwitchController &accounts)
    : QObject(&page), quickSwitchPage_(&page), functionKeysPage_(&functions), config_(config),
      quickSwitchService_(&service), windowCatalog_(&catalog)
{
    const auto setCapture = [&accounts, &service](bool enabled) {
        accounts.setInputCaptureActive(enabled);
        if (enabled) {
            service.beginCapture();
        } else {
            service.cancelCapture();
        }
    };
    for (KeyCapturePage *capturePage : QList<KeyCapturePage *>{&page, &functions}) {
        connect(capturePage, &KeyCapturePage::captureRequested, &service, setCapture);
        connect(&service, &QuickSwitchService::inputCaptured, capturePage, &KeyCapturePage::captureInput);
    }
    connect(quickSwitchPage_, &QuickSwitchPage::keysChanged, this,
            [this](const QStringList &previousKeys, const QStringList &nextKeys) {
                if (previousKeys == config_.quickSwitch.previousClientKeys &&
                    nextKeys == config_.quickSwitch.nextClientKeys) {
                    return;
                }
                config_.quickSwitch.previousClientKeys = previousKeys;
                config_.quickSwitch.nextClientKeys = nextKeys;
                quickSwitchService_->updateKeys(previousKeys, nextKeys);
                emit persistRequested();
            });
    connect(&functions, &QuickFunctionKeysPage::activateSourceChanged, this, [this](bool enabled) {
        config_.activateSourceOnColorLogicTrigger = enabled;
        emit automaticActivationChanged();
        emit persistRequested();
    });
    connect(&functions, &QuickFunctionKeysPage::cooldownChanged, this, [this](int milliseconds) {
        if (!isValidAutomaticActivationCooldownMs(milliseconds)) {
            return;
        }
        config_.automaticActivationCooldownMs = milliseconds;
        emit cooldownChanged(milliseconds);
        emit persistRequested();
    });
    connect(&functions, &QuickFunctionKeysPage::mouseQuietPeriodChanged, this, [this](int milliseconds) {
        if (!isValidAutomaticActivationMouseQuietPeriodMs(milliseconds)) {
            return;
        }
        config_.automaticActivationMouseQuietPeriodMs = milliseconds;
        emit mouseQuietPeriodChanged(milliseconds);
        emit persistRequested();
    });
    connect(functionKeysPage_, &QuickFunctionKeysPage::triggerSwitchKeyChanged, this,
            [this](const QString &key) {
                if (key == config_.quickSwitch.triggerSwitchKey) {
                    return;
                }
                config_.quickSwitch.triggerSwitchKey = key;
                quickSwitchService_->updateTriggerSwitchKey(key);
                emit persistRequested();
            });
    connect(functionKeysPage_, &QuickFunctionKeysPage::triggerSwitchRecentSecondsChanged, this,
            [this](int seconds) {
                config_.quickSwitch.triggerSwitchRecentSeconds = seconds;
                emit persistRequested();
            });
    connect(&functions, &QuickFunctionKeysPage::logicShortcutsChanged, this,
            [this](const QList<LogicShortcut> &shortcuts) {
                config_.quickSwitch.logicShortcuts = shortcuts;
                updateLogicShortcuts();
                emit persistRequested();
            });
    connect(&page, &QuickSwitchPage::accountsChanged, this,
            [this](const QList<AccountConfig> &updated) {
                config_.quickSwitch.accounts = updated;
                emit persistRequested();
            });
    connect(&page, &QuickSwitchPage::cycleGroupChanged, this,
            [this](int index, const CycleGroup &group) {
                config_.quickSwitch.cycleGroups.at(index) = group;
                emit persistRequested();
            });
    connect(&page, &QuickSwitchPage::activeCycleGroupChanged, this, [this](int index) {
        config_.quickSwitch.activeCycleGroup = index;
        emit persistRequested();
    });
    connect(&page, &QuickSwitchPage::accountsRefreshRequested, this, [this] { refreshAccounts(true); });
}

void QuickSwitchController::refresh()
{
    quickSwitchPage_->setKeys(config_.quickSwitch.previousClientKeys, config_.quickSwitch.nextClientKeys);
    functionKeysPage_->setAutomaticActivation(config_.activateSourceOnColorLogicTrigger,
                                              config_.automaticActivationCooldownMs,
                                              config_.automaticActivationMouseQuietPeriodMs);
    functionKeysPage_->setTriggerSwitch(config_.quickSwitch.triggerSwitchKey,
                                        config_.quickSwitch.triggerSwitchRecentSeconds);
    refreshLogicRules();
    refreshAccounts(false);
}

void QuickSwitchController::refreshLogicRules()
{
    functionKeysPage_->setLogicRules(config_.colorRules, config_.quickSwitch.logicShortcuts);
    updateLogicShortcuts();
}

void QuickSwitchController::updateLogicShortcuts()
{
    // Keep missing rules visible for removal, but do not reserve their keys in the hook.
    QSet<int> rules;
    for (const auto &rule : config_.colorRules) { rules.insert(rule.number); }
    auto active = config_.quickSwitch.logicShortcuts;
    active.removeIf([&rules](const LogicShortcut &shortcut) {
        return (shortcut.fromRule > 0 && !rules.contains(shortcut.fromRule))
            || (shortcut.toRule > 0 && !rules.contains(shortcut.toRule));
    });
    quickSwitchService_->updateLogicShortcuts(active);
}

void QuickSwitchController::refreshAccounts(bool force)
{
    QStringList titles;
    try {
        for (const auto &client : windowCatalog_->windows(force)) {
            titles.append(client.title);
        }
    } catch (const std::exception &error) {
        RuntimeLogger::writeEvent(
            QStringLiteral("accounts_refresh_failed"),
            QJsonObject{{QStringLiteral("reason"), QString::fromUtf8(error.what())}});
        if (force) {
            return;
        }
    }
    quickSwitchPage_->setAccounts(titles, config_.quickSwitch);
}
