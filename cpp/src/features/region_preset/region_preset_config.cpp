#include "features/region_preset/region_preset_config.h"
#include "features/color_rule/logic_binding_plan.h"

bool addRegionPreset(AppConfig& config, RegionPreset preset)
{
    preset.name = preset.name.trimmed();
    if (preset.name.isEmpty() || preset.region.width() <= 0 || preset.region.height() <= 0) {
        return false;
    }
    for (const auto& current : config.regionPresets) {
        if (current.name.compare(preset.name, Qt::CaseInsensitive) == 0) {
            return false;
        }
    }
    config.regionPresets.append(std::move(preset));
    return true;
}

bool renameRegionPreset(AppConfig& config, int index, const QString& name)
{
    const auto trimmed = name.trimmed();
    if (index < 0 || index >= config.regionPresets.size() || trimmed.isEmpty()) {
        return false;
    }
    for (int current = 0; current < config.regionPresets.size(); ++current) {
        if (current != index &&
            config.regionPresets[current].name.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return false;
        }
    }
    const QString oldId = logicRegionPresetId(config.regionPresets[index].name);
    const QString newId = logicRegionPresetId(trimmed);
    for (auto& rule : config.colorRules) {
        for (auto& condition : rule.windowConditions) {
            if (condition.replicaId == oldId) { condition.replicaId = newId; }
        }
        if (rule.targetReplicaId == oldId) { rule.targetReplicaId = newId; }
        for (auto& setting : rule.windowSwitches) {
            if (setting.replicaId == oldId) { setting.replicaId = newId; }
        }
    }
    for (auto& binding : config.logicBindings) {
        if (binding.windowIds.contains(oldId)) {
            binding.windowIds.insert(newId, binding.windowIds.take(oldId));
        }
    }
    config.regionPresets[index].name = trimmed;
    const auto renameReplicas = [&](QList<ReplicaConfig>& replicas) {
        for (auto& replica : replicas) {
            if (logicRegionPresetId(replica.regionPresetName) == oldId) {
                replica.regionPresetName = trimmed;
            }
        }
    };
    renameReplicas(config.replicas);
    for (auto& slot : config.presets) { renameReplicas(slot.replicas); }
    return true;
}

bool removeRegionPreset(AppConfig& config, int index)
{
    if (index < 0 || index >= config.regionPresets.size()) {
        return false;
    }
    config.regionPresets.removeAt(index);
    return true;
}
