#include "features/region_preset/region_preset_config.h"
#include <QUuid>

bool addRegionPreset(QList<RegionPreset>& presets, RegionPreset preset)
{
    preset.name = preset.name.trimmed();
    if (preset.name.isEmpty() || preset.region.width() <= 0 || preset.region.height() <= 0) {
        return false;
    }
    for (const auto& current : presets) {
        if (current.name.compare(preset.name, Qt::CaseInsensitive) == 0) {
            return false;
        }
    }
    if (preset.id.isEmpty()) { preset.id = QUuid::createUuid().toString(QUuid::WithoutBraces); }
    for (const auto& current : presets) {
        if (current.id == preset.id) { return false; }
    }
    presets.append(std::move(preset));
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
    auto& preset = config.regionPresets[index];
    const auto oldName = preset.name;
    preset.name = trimmed;
    const auto renameReplicas = [&](QList<ReplicaConfig>& replicas) {
        for (auto& replica : replicas) {
            if (replica.regionPresetId == preset.id ||
                (replica.regionPresetId.isEmpty() && replica.regionPresetName == oldName)) {
                replica.regionPresetId = preset.id;
                replica.regionPresetName = trimmed;
            }
        }
    };
    renameReplicas(config.replicas);
    for (auto& slot : config.presets) { renameReplicas(slot.replicas); }
    return true;
}

bool removeRegionPreset(QList<RegionPreset>& presets, int index)
{
    if (index < 0 || index >= presets.size()) {
        return false;
    }
    presets.removeAt(index);
    return true;
}
