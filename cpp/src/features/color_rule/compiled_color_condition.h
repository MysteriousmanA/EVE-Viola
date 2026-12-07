#pragma once

#include <optional>

#include "config/config_types.h"

struct CompiledColorCondition {
    PixelColorTarget target;
    std::optional<TriggerCondition> comparison;

    [[nodiscard]] bool matches(const PixelStatistics& statistics) const;
};

// Omitted conditions have no entry. An invalid expression keeps its target
// but cannot match a sample.
[[nodiscard]] std::optional<CompiledColorCondition> compileColorCondition(
    const ColorRuleCondition& condition);
