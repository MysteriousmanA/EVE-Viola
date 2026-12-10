#pragma once

#include "config/config_types.h"

enum class ColorRuleOutcome { Completed, Failed, RateLimited };

struct ColorRuleTransition {
    bool replay{};
    bool jump{};
    bool clearFlash{};
};

// A replay waits for another matching sample. Each engine resolves its own
// jump destination (the other slot or a numbered window rule).
[[nodiscard]] constexpr ColorRuleTransition colorRuleTransition(
    PostTriggerAction action, ColorRuleOutcome outcome) noexcept
{
    switch (action) {
    case PostTriggerAction::Loop:
        return {.replay = outcome != ColorRuleOutcome::Failed};
    case PostTriggerAction::Jump:
        return {.replay = outcome == ColorRuleOutcome::RateLimited,
                .jump = outcome == ColorRuleOutcome::Completed};
    case PostTriggerAction::ReverseWait:
        // A blocked edge is dropped. Even failed feedback ends the flash.
        return {.clearFlash = outcome != ColorRuleOutcome::RateLimited};
    }
    return {};
}
