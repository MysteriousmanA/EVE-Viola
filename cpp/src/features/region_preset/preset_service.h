#pragma once

#include "config/config_types.h"

struct PresetWorkspace {
    std::array<PresetConfig, kPresetCount>& presets;
    int& defaultPresetSlot;
    QList<ReplicaConfig>& replicas;
    QList<LogicBindingConfig>& logicBindings;
    const QList<ColorRule>& colorRules;
    const QList<RegionPreset>& regionPresets;
};

inline PresetWorkspace presetWorkspace(AppConfig& config)
{
    return {config.presets, config.defaultPresetSlot, config.replicas, config.logicBindings,
        config.colorRules, config.regionPresets};
}

class PresetService final {
public:
    static bool save(PresetWorkspace workspace, int slot, const QList<ReplicaConfig>& replicas);
    static bool load(PresetWorkspace workspace, int slot);
    static bool remove(PresetWorkspace workspace, int slot);
};
