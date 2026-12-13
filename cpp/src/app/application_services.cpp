#include "app/application_services.h"

#include <utility>
#include <QJsonObject>
#include <QWidget>

#include "platform/qt_audio_channel.h"
#include "runtime/runtime_logger.h"
#include "runtime/window_activation_diagnostics.h"
#include "ui/replica_window.h"

ApplicationServices::ApplicationServices(NativeGateway& native, QString directory, QWidget& host,
    RegionCaptureController::Message message, std::function<void()> applyPolicy)
    : gateway(native)
    , catalog(native.windowCatalog())
    , activation([this](std::uintptr_t hwnd) { return gateway.activateWindow(hwnd); },
        ActivationCoordinator::Clock{}, windowActivationDiagnostics())
    , statistics(native.statisticsCaptureFunction(), native.frameCaptureFunction(), &host)
    , audio(createQtAudioChannel, &host)
    , colorRuntime(audio, &host)
    , persistence(std::move(directory), config, replicas)
    , shortcuts(activation, &host)
    , workspace(replicas, makeReplicaWindowServices(native, statistics), activation, audio)
    , restore({config.replicas, config.logicBindings, config.colorRules, config.regionPresets,
          config.colorTolerances, config.lockedReplicaSizeIds, config.restoreWindowsWithGame},
          replicas, workspace, host)
    , colorLogic({config.colorRules, config.nextColorRuleNumber, config.logicBindings,
          config.regionPresets, config.colorTolerances},
          catalog, replicas, restore, workspace.registry(), colorRuntime, &host)
    , accounts([this](std::uintptr_t hwnd) { return gateway.activateWindow(hwnd); },
          [this](quintptr hwnd) { return shortcuts.isForegroundWindow(hwnd); },
          [this](quint64 session) { return shortcuts.isTriggerSwitchHoldActive(session); },
          catalog, config.quickSwitch, &host)
    , capture({[this] { return catalog.windows(true); }, locateWindowCaptureGeometry,
          [this](std::uintptr_t hwnd) { return gateway.clientSize(hwnd); }},
          policy, &host, [this](ReplicaId id) { return workspace.registry().window(id); },
          std::move(message), std::move(applyPolicy))
{
    QObject::connect(&restore, &ReplicaRestoreCoordinator::replicasRestored,
        &colorLogic, &ColorLogicCoordinator::refreshReplicaTargets);
    QObject::connect(&restore, &ReplicaRestoreCoordinator::aboutToRestoreReplicas,
        &persistence, &ConfigurationPersistenceCoordinator::cancelPending);
    QObject::connect(&colorRuntime, &WindowColorLogicRuntime::accountTriggersChanged,
        &accounts, &AccountSwitchController::setAccountTriggers);
    QObject::connect(&shortcuts, &QuickSwitchService::logicShortcutPressed,
        &colorLogic, &ColorLogicCoordinator::applyShortcut);
    QObject::connect(&shortcuts, &QuickSwitchService::switchRequested,
        &accounts, &AccountSwitchController::switchEveClient);
    QObject::connect(&shortcuts, &QuickSwitchService::triggerSwitchHoldStarted,
        &accounts, &AccountSwitchController::beginTriggerSwitchHold);
    QObject::connect(&shortcuts, &QuickSwitchService::triggerSwitchHoldEnded,
        &accounts, &AccountSwitchController::endTriggerSwitchHold);
    QObject::connect(&shortcuts, &QuickSwitchService::hookError, &shortcuts, [](const QString& error) {
        RuntimeLogger::writeEvent(QStringLiteral("quick_switch_hook_failed"),
            QJsonObject{{QStringLiteral("message"), error}});
    });
}

void ApplicationServices::restoreWorkspace(bool rebuild)
{
    const auto snapshot = catalog.snapshot();
    restore.restoreWorkspace(statistics, snapshot, rebuild);
    colorLogic.applySnapshot(snapshot, true);
}
