#include "features/replica/replica_sampling_plan.h"

#include <utility>

std::optional<ReplicaSamplingRequest> planReplicaSampling(
    std::optional<std::uintptr_t> source, const std::optional<QRect>& region, int intervalMs,
    bool managedBySharedRules, const QList<PixelColorTarget>& displayColors,
    const QList<PixelColorTarget>& sharedRuleColors, const QList<ColorRule>& localRules,
    const std::array<int, 2>& localSlots)
{
    if (!source || intervalMs == kStatisticsIntervalDisabledMs
        || (managedBySharedRules && sharedRuleColors.isEmpty())) {
        return std::nullopt;
    }

    auto targets = displayColors;
    const auto appendTarget = [&targets](const PixelColorTarget& target) {
        if (!targets.contains(target)) {
            targets.append(target);
        }
    };
    for (const auto& target : sharedRuleColors) {
        appendTarget(target);
    }
    for (const auto& rule : localRules) {
        if (rule.number != localSlots[0] && rule.number != localSlots[1]) {
            continue;
        }
        for (const auto& condition : {rule.triggerCondition1, rule.triggerCondition2}) {
            if (!condition.isEmpty() && pixelColorValue(condition.pixel).isValid()) {
                appendTarget({condition.pixel, condition.tolerance});
            }
        }
    }
    return ReplicaSamplingRequest{*source, region, intervalMs, std::move(targets)};
}
