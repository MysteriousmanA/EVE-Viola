#include "config/startup_config.h"

#include "config/config_types.h"
#include "features/color_rule/color_rule_config.h"
#include "features/color_rule/logic_binding_plan.h"
#include "features/region_preset/preset_service.h"

void prepareStartupConfig(AppConfig& config)
{
    migrateWindowColorLogic(config);

    // Older caches may have preset 1 saved without an explicit startup selection.
    if (config.defaultPresetSlot == 0 && config.presets[0].hasConfig) {
        config.defaultPresetSlot = 1;
    }
    const int slot = config.defaultPresetSlot;
    const bool hasStartupPreset = slot >= 1 && slot <= kPresetCount && config.presets[slot - 1].hasConfig;
    if (hasStartupPreset) {
        // Legacy references must resolve against the windows selected for this startup.
        config.replicas = config.presets[slot - 1].replicas;
    }

    migrateLogicBindings(config);
    migrateLogicRegionReferences(config);
    if (hasStartupPreset) {
        static_cast<void>(PresetService::load(presetWorkspace(config), slot - 1));
    }
}
