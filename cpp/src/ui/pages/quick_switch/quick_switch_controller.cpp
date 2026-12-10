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

QuickSwitchController::QuickSwitchController(QuickSwitchPage &page, QuickFunctionKeysPage &functions,
                                             AppConfig &config, QuickSwitchService &service,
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
    functionKeysPage_->setConfig(config_);
    refreshAccounts(false);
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
