#include "features/region_preset/preset_service.h"
#include "config/logic_binding_keys.h"
#include "features/color_rule/logic_binding_plan.h"
#include <QSet>
#include <utility>

namespace {

LogicBindingConfig bindingForSnapshot(LogicBindingConfig binding, const QList<ColorRule>& colorRules,
    const QList<RegionPreset>& regionPresets, const QList<ReplicaConfig>& replicas, bool inferLegacyState = false)
{
    // A legacy preset has no saved enabled flag. Re-evaluate its own windows,
    // rather than inheriting the flag or stale associations of the last preset.
    if (inferLegacyState) { binding.enabled = true; }
    const auto plan = planLogicBinding(binding, colorRules, logicRegionTemplates(regionPresets), 1);
    bool complete = plan.error.isEmpty() && !plan.windows.isEmpty() && !binding.sourceTitle.isEmpty();
    QSet<QString> matchedIds;
    for (const auto& required : plan.windows) {
        QString templateId;
        for (const auto& preset : regionPresets) {
            if (preset.id == required.regionPresetId) { templateId = logicRegionPresetId(preset); break; }
        }
        const ReplicaConfig* matched = nullptr;
        for (const auto& replica : replicas) {
            if (replica.customRegion && !binding.windowIds.contains(templateId)) { continue; }
            if (replica.id == required.id && replica.sourceTitle == binding.sourceTitle) {
                matched = &replica;
                break;
            }
        }
        // Old presets may predate explicit template-to-window associations.
        if (!matched && (inferLegacyState || !binding.windowIds.contains(templateId))) {
            bool ambiguous = false;
            bool foundGenerated = false;
            for (const auto& replica : replicas) {
                if (replica.customRegion) { continue; }
                if (replica.sourceTitle != binding.sourceTitle || matchedIds.contains(replica.id)) { continue; }
                if (!replica.regionPresetId.isEmpty() && replica.regionPresetId != required.regionPresetId) { continue; }
                const bool generated = replica.id.startsWith(QStringLiteral("logic:")) && !replica.regionPresetId.isEmpty();
                if (!generated && (foundGenerated || replica.capturedRegion != required.capturedRegion)) { continue; }
                ambiguous = matched && foundGenerated == generated;
                matched = &replica;
                foundGenerated = generated;
            }
            if (ambiguous) { matched = nullptr; }
        }
        if (!matched || matchedIds.contains(matched->id) || templateId.isEmpty()) {
            complete = false;
            continue;
        }
        matchedIds.insert(matched->id);
        binding.windowIds.insert(templateId, matched->id);
    }
    binding.enabled = binding.enabled && complete;
    return binding;
}

} // namespace

bool PresetService::save(PresetWorkspace workspace, int slot, const QList<ReplicaConfig>& replicas)
{
    if (slot < 0 || slot >= kPresetCount) { return false; }
    auto& preset = workspace.presets[slot];
    if (preset.name.isEmpty()) { preset.name = QStringLiteral("预设 %1").arg(slot + 1); }
    preset.hasConfig = true;
    preset.replicas = replicas;
    preset.logicBindings = QList<LogicBindingConfig>{};
    for (const auto& binding : std::as_const(workspace.logicBindings)) {
        preset.logicBindings->append(bindingForSnapshot(
            binding, workspace.colorRules, workspace.regionPresets, replicas));
    }
    return true;
}

bool PresetService::load(PresetWorkspace workspace, int slot)
{
    if (slot < 0 || slot >= kPresetCount || !workspace.presets[slot].hasConfig) { return false; }
    workspace.replicas = workspace.presets[slot].replicas;
    const auto& savedBindings = workspace.presets[slot].logicBindings;
    for (auto& binding : workspace.logicBindings) {
        if (savedBindings) {
            const LogicBindingConfig* saved = nullptr;
            for (const auto& candidate : *savedBindings) {
                if (candidate.id == binding.id) { saved = &candidate; break; }
            }
            if (!saved) { binding.enabled = false; continue; }
            binding = *saved;
        }
        binding = bindingForSnapshot(binding, workspace.colorRules, workspace.regionPresets,
            workspace.replicas, !savedBindings.has_value());
    }
    normalizeLogicBindings(workspace.logicBindings, workspace.presets);
    return true;
}

bool PresetService::remove(PresetWorkspace workspace, int slot)
{
    if (slot < 0 || slot >= kPresetCount) { return false; }
    workspace.presets[slot] = PresetConfig{};
    if (workspace.defaultPresetSlot == slot + 1) { workspace.defaultPresetSlot = 0; }
    return true;
}
