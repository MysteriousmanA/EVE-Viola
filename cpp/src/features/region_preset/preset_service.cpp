#include "features/region_preset/preset_service.h"
#include "config/logic_binding_keys.h"
#include "features/color_rule/logic_binding_plan.h"
#include <QSet>

namespace {

LogicBindingConfig bindingForSnapshot(LogicBindingConfig binding, const AppConfig& config,
    const QList<ReplicaConfig>& replicas, bool inferLegacyState = false)
{
    // A legacy preset has no saved enabled flag. Re-evaluate its own windows,
    // rather than inheriting the flag or stale associations of the last preset.
    if (inferLegacyState) { binding.enabled = true; }
    const auto plan = planLogicBinding(binding, config.colorRules,
        logicRegionTemplates(config.regionPresets), 1);
    bool complete = plan.error.isEmpty() && !plan.windows.isEmpty() && !binding.sourceTitle.isEmpty();
    QSet<QString> matchedIds;
    for (const auto& required : plan.windows) {
        const ReplicaConfig* matched = nullptr;
        for (const auto& replica : replicas) {
            if (replica.id == required.id && replica.sourceTitle == binding.sourceTitle) {
                matched = &replica;
                break;
            }
        }
        // Old presets may predate explicit template-to-window associations.
        const auto templateId = [&] {
            for (const auto& preset : config.regionPresets) {
                const auto id = logicRegionPresetId(preset.name);
                if (binding.windowIds.value(id, QStringLiteral("logic:%1:%2").arg(binding.id, id)) == required.id) {
                    return id;
                }
            }
            return QString{};
        }();
        if (!matched && (inferLegacyState || !binding.windowIds.contains(templateId))) {
            for (const auto& replica : replicas) {
                if (replica.sourceTitle == binding.sourceTitle && replica.capturedRegion == required.capturedRegion
                    && !matchedIds.contains(replica.id)) {
                    if (matched) { matched = nullptr; break; } // Ambiguous ownership.
                    matched = &replica;
                }
            }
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

const WindowInfo* PresetService::findSource(const QList<WindowInfo>& windows, const QString& title)
{
    const WindowInfo* result = nullptr;
    for (const auto& window : windows) {
        if (window.title == title) {
            if (result != nullptr) { return nullptr; }
            result = &window;
        }
    }
    return result;
}
PresetService::RestorePlan PresetService::planRestore(const QList<ReplicaConfig>& replicas,
    const QList<WindowInfo>& windows, bool restoreWithGame)
{
    RestorePlan plan;
    for (const auto& replica : replicas) {
        if (restoreWithGame && !replica.sourceTitle.isEmpty()
            && findSource(windows, replica.sourceTitle) == nullptr) {
            plan.dormant.append(replica);
        } else {
            plan.active.append(replica);
        }
    }
    return plan;
}
QList<ReplicaConfig> PresetService::takeRestorable(ReplicaController& controller,
    const QList<WindowInfo>& windows)
{
    QList<ReplicaConfig> result;
    for (int index = controller.dormantConfigs().size() - 1; index >= 0; --index) {
        const auto config = controller.dormantConfigs().at(index);
        if (findSource(windows, config.sourceTitle) != nullptr) {
            result.append(config);
            static_cast<void>(controller.removeDormantAt(index));
        }
    }
    return result;
}
bool PresetService::save(AppConfig& config, int slot, const QList<ReplicaConfig>& replicas)
{
    if (slot < 0 || slot >= kPresetCount) { return false; }
    auto& preset = config.presets[slot];
    if (preset.name.isEmpty()) { preset.name = QStringLiteral("预设 %1").arg(slot + 1); }
    preset.hasConfig = true;
    preset.replicas = replicas;
    preset.logicBindings = QList<LogicBindingConfig>{};
    for (const auto& binding : config.logicBindings) {
        preset.logicBindings->append(bindingForSnapshot(binding, config, replicas));
    }
    return true;
}
bool PresetService::load(AppConfig& config, int slot)
{
    if (slot < 0 || slot >= kPresetCount || !config.presets[slot].hasConfig) { return false; }
    config.replicas = config.presets[slot].replicas;
    const auto& savedBindings = config.presets[slot].logicBindings;
    for (auto& binding : config.logicBindings) {
        if (savedBindings) {
            const LogicBindingConfig* saved = nullptr;
            for (const auto& candidate : *savedBindings) {
                if (candidate.id == binding.id) { saved = &candidate; break; }
            }
            if (!saved) { binding.enabled = false; continue; }
            binding = *saved;
        }
        binding = bindingForSnapshot(binding, config, config.replicas, !savedBindings.has_value());
    }
    normalizeLogicBindings(config);
    return true;
}
bool PresetService::remove(AppConfig& config, int slot)
{
    if (slot < 0 || slot >= kPresetCount) { return false; }
    config.presets[slot] = PresetConfig{};
    if (config.defaultPresetSlot == slot + 1) { config.defaultPresetSlot = 0; }
    return true;
}
