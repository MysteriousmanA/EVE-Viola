#include "app/application_startup.h"

#include "app/application_services.h"
#include "features/desktop_pet/desktop_pet_settings_store.h"

std::optional<QString> startApplication(ApplicationServices& services,
    const std::function<void()>& prepareWindow, const std::function<void()>& applyPolicy)
{
    QString error;
    const bool loaded = services.persistence.load(&error);
    const auto pet = DesktopPetSettingsStore(services.persistence.directoryPath()).load();
    services.policy.desktopPetMode = desktopPetModesFromSettings(pet.settings).activeMode();
    services.colorRuntime.setMode(services.policy.desktopPetMode);

    // Restoration synchronously presents new rows and windows.
    prepareWindow();
    const auto configured = services.config.replicas;
    services.restoreWorkspace(false);
    if (services.config.replicas != configured) {
        services.persistence.schedule(services.restore.inProgress());
    }
    applyPolicy();
    const auto& keys = services.config.quickSwitch;
    services.shortcuts.start(keys.previousClientKeys, keys.nextClientKeys, keys.triggerSwitchKey);

    if (!loaded) { return error; }
    return std::nullopt;
}
