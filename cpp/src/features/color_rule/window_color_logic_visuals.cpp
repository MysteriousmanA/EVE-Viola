#include "features/color_rule/window_color_logic_visuals.h"

#include "config/config_types.h"

QHash<QString, WindowColorLogicVisualState> windowColorLogicVisuals(
    const QList<ColorRule>& rules, const QSet<int>& triggeredRules,
    const std::function<bool(int)>& isRuleActive)
{
    QHash<QString, WindowColorLogicVisualState> visuals;
    for (const auto& rule : rules) {
        if (!isRuleActive(rule.number)) { continue; }
        const bool flash = triggeredRules.contains(rule.number);
        bool hasBorderTargets = false;
        for (const auto& setting : rule.windowSwitches) {
            if (!setting.borderColor.isValid()) { continue; }
            hasBorderTargets = true;
            auto& state = visuals[setting.replicaId];
            // The first active border wins. Later rules can still request flashing.
            if (!state.borderColor.isValid()) { state.borderColor = setting.borderColor; }
            state.flashing = state.flashing || flash;
        }
        if (flash && !hasBorderTargets) {
            visuals[rule.targetReplicaId].flashing = true;
        }
    }
    return visuals;
}
