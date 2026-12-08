#include "features/color_rule/window_color_logic_visuals.h"

#include "config/config_types.h"

QHash<QString, WindowColorLogicVisualState> windowColorLogicVisuals(
    const QList<ColorRule>& rules, const QSet<int>& triggeredRules,
    const std::function<bool(int)>& isRuleActive)
{
    QHash<QString, WindowColorLogicVisualState> visuals;
    QList<QString> fallbackFlashTargets;
    for (const auto& rule : rules) {
        if (!isRuleActive(rule.number)) { continue; }
        const bool flash = triggeredRules.contains(rule.number);
        bool hasBorderTargets = false;
        for (const auto& setting : rule.windowSwitches) {
            if (!setting.borderColor.isValid()) { continue; }
            hasBorderTargets = true;
            auto& state = visuals[setting.replicaId];
            // Flashing borders take precedence. Rule order breaks ties.
            if (!state.borderColor.isValid() || (flash && !state.flashing)) {
                state.borderColor = setting.borderColor;
            }
            state.flashing = state.flashing || flash;
        }
        if (flash && !hasBorderTargets) {
            fallbackFlashTargets.append(rule.targetReplicaId);
        }
    }
    for (const auto& id : fallbackFlashTargets) {
        visuals[id].flashing = true;
    }
    return visuals;
}
