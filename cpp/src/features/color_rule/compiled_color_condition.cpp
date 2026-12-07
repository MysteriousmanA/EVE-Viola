#include "features/color_rule/compiled_color_condition.h"

#include "features/color_rule/trigger_condition.h"

std::optional<CompiledColorCondition> compileColorCondition(const ColorRuleCondition& condition)
{
    if (condition.isEmpty()) { return std::nullopt; }
    return CompiledColorCondition{
        {condition.pixel, condition.tolerance}, parseTriggerCondition(condition.expression),
    };
}

bool CompiledColorCondition::matches(const PixelStatistics& statistics) const
{
    if (!comparison) { return false; }
    const auto count = statistics.count(target);
    return count >= 0 && evaluateTriggerCondition(*comparison, static_cast<double>(count));
}
