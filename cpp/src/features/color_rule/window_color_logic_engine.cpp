#include "features/color_rule/window_color_logic_engine.h"
#include "features/color_rule/color_rule_transition.h"
#include "features/replica/pixel_statistics.h"
#include <utility>

void WindowColorLogicEngine::configure(const QList<ColorRule>& rules, bool preserveUnchanged)
{
    QList<State> updated;
    for (const auto& rule : rules) {
        const State* previous = nullptr;
        if (preserveUnchanged) {
            for (const auto& state : states_) {
                if (state.rule == rule) { previous = &state; break; }
            }
        }
        if (previous) { updated.append(*previous); }
        else {
            State state{rule, rule.enabled};
            for (const auto& condition : rule.windowConditions) {
                state.conditions.append({condition.replicaId, compileColorCondition(condition)});
            }
            updated.append(std::move(state));
        }
    }
    states_ = std::move(updated);
    stateIndexes_.clear();
    inputs_.clear();
    for (qsizetype i = 0; i < states_.size(); ++i) {
        const auto& state = states_.at(i);
        const int ruleNumber = state.rule.number;
        if (!stateIndexes_.contains(ruleNumber)) { stateIndexes_.insert(ruleNumber, i); }
        // Include inactive rules too. A jump or toggle can enable them without
        // reconfiguration. Preserve rule order and visit each rule once per sample.
        for (const auto& [replicaId, condition] : state.conditions) {
            if (replicaId.isEmpty() || !condition || !pixelColorValue(condition->target.color).isValid()) {
                continue;
            }
            auto& input = inputs_[replicaId];
            if (input.rules.isEmpty() || input.rules.last() != i) { input.rules.append(i); }
            if (!input.colors.contains(condition->target)) { input.colors.append(condition->target); }
        }
    }
    if (!preserveUnchanged) { samples_.clear(); }
    for (auto it = samples_.begin(); it != samples_.end();) {
        if (!watches(it.key())) { it = samples_.erase(it); }
        else { ++it; }
    }
}

bool WindowColorLogicEngine::ruleActive(int number) const
{
    const auto index = stateIndexes_.constFind(number);
    return index != stateIndexes_.cend() && states_.at(index.value()).active;
}

bool WindowColorLogicEngine::conditionMet(int number, qint64 now) const
{
    const auto index = stateIndexes_.constFind(number);
    return index != stateIndexes_.cend() && conditionMet(states_.at(index.value()), now);
}

bool WindowColorLogicEngine::ruleTriggered(int number, qint64 now) const
{
    const auto index = stateIndexes_.constFind(number);
    if (index == stateIndexes_.cend()) { return false; }
    const auto& state = states_.at(index.value());
    // A key press can arrive before the expiry timer is delivered.
    return state.match == Match::Triggered && conditionMet(state, now);
}

bool WindowColorLogicEngine::conditionMet(const State& state, qint64 now) const
{
    if (!state.active || state.conditions.isEmpty()) { return false; }
    const bool any = state.rule.triggerConditionRelation == TriggerConditionRelation::Or;
    for (const auto& [replicaId, condition] : state.conditions) {
        const auto sample = samples_.constFind(replicaId);
        const bool met = !replicaId.isEmpty() && condition && sample != samples_.cend()
            && now < sample->expiresAt && condition->matches(sample->statistics);
        if (any && met) { return true; }
        if (!any && !met) { return false; }
    }
    return !any;
}

void WindowColorLogicEngine::refreshConditions(qint64 now)
{
    for (auto& state : states_) {
        const bool met = conditionMet(state, now);
        if (!met) { state.match = Match::None; state.replay = false; }
    }
}

bool WindowColorLogicEngine::State::tryRecordTrigger(qint64 now)
{
    if (rule.triggerLimitCount <= 0) { return true; }
    const auto cutoff = now - 1000LL * rule.triggerLimitSeconds;
    while (!recentTriggers.isEmpty() && recentTriggers.first() <= cutoff) {
        recentTriggers.removeFirst();
    }
    if (recentTriggers.size() >= rule.triggerLimitCount) { return false; }
    recentTriggers.append(now);
    return true;
}

QList<WindowLogicTrigger> WindowColorLogicEngine::observe(const QString& id,
    const PixelStatistics& statistics, qint64 now, int validityMs, bool notificationOnly)
{
    // A replacement may arrive before the event loop delivers the expiry timer.
    // Observe the gap first so a fresh match can trigger again.
    expire(now);
    const auto input = inputs_.constFind(id);
    if (input == inputs_.cend()) { return {}; }
    samples_.insert(id, {statistics, now + qMax(1, validityMs)});
    QList<WindowLogicTrigger> result;
    for (const auto index : input->rules) {
        auto& state = states_[index];
        if (!conditionMet(state, now)) {
            state.match = Match::None;
            state.replay = false;
            continue;
        }
        const bool trigger = !state.pending && (state.match == Match::None || state.replay);
        if (state.match != Match::Triggered) { state.match = Match::Matched; }
        if (trigger) {
            if (!state.tryRecordTrigger(now)) {
                // Edge-only alerts are dropped. Loops and jumps may act on a
                // fresh matching sample once capacity returns, without a timer.
                state.replay = !notificationOnly && colorRuleTransition(
                    state.rule.postTriggerAction, ColorRuleOutcome::RateLimited).replay;
                continue;
            }
            state.match = Match::Triggered;
            state.replay = false;
            state.pending = ++nextToken_;
            if (!notificationOnly) { ++state.count; }
            result.append({state.rule, state.pending});
        }
    }
    return result;
}

void WindowColorLogicEngine::invalidate(const QString& id, qint64 now)
{
    samples_.remove(id);
    refreshConditions(now);
}
void WindowColorLogicEngine::expire(qint64 now)
{
    const auto removed = samples_.removeIf([now](QHash<QString, Sample>::iterator it) {
        return it.value().expiresAt <= now;
    });
    if (removed) { refreshConditions(now); }
}

std::optional<qint64> WindowColorLogicEngine::nextExpiry() const
{
    std::optional<qint64> next;
    for (const auto& sample : samples_) {
        if (!next || sample.expiresAt < *next) { next = sample.expiresAt; }
    }
    return next;
}

void WindowColorLogicEngine::resetObservations()
{
    samples_.clear();
    for (auto& state : states_) {
        state.match = Match::None; state.replay = false; state.pending = 0;
    }
}

WindowLogicCompletion WindowColorLogicEngine::complete(quint64 token, bool succeeded)
{
    if (!token) { return {}; }
    for (auto& state : states_) {
        if (state.pending != token) { continue; }
        state.pending = 0;
        if (state.match == Match::None) { return {}; }
        const auto transition = colorRuleTransition(state.rule.postTriggerAction,
            succeeded ? ColorRuleOutcome::Completed : ColorRuleOutcome::Failed);
        const WindowLogicCompletion completion{
            .clearFlash = transition.clearFlash, .syncSampling = transition.jump};
        if (state.match == Match::Rearmed) {
            state.match = Match::None;
            return completion;
        }
        state.replay = transition.replay;
        if (!transition.jump) { return completion; }

        const int jump = state.rule.jumpToRule;
        state.setActive(false);
        if (jump > 0) {
            for (auto& target : states_) {
                if (target.rule.number != jump) { continue; }
                // Reset the edge but preserve feedback already running on the target.
                target.active = true;
                target.match = target.pending ? Match::Rearmed : Match::None;
                target.replay = false;
            }
        }
        return completion;
    }
    return {};
}
void WindowColorLogicEngine::suppress(quint64 token) { complete(token, false); }
void WindowColorLogicEngine::State::setActive(bool enabled)
{
    active = enabled;
    match = Match::None;
    replay = false;
    pending = 0;
}

QSet<int> WindowColorLogicEngine::transitionRules(const QSet<int>& stop, const QSet<int>& start)
{
    // Validate both ends before stopping anything. An empty source starts rules
    // independently. A specified source must still be running.
    for (int number : stop) {
        if (!ruleActive(number) || start.contains(number)) { return {}; }
    }
    for (int number : start) {
        if (!stateIndexes_.contains(number)) { return {}; }
    }
    QSet<int> changed;
    for (int number : stop) {
        states_[stateIndexes_.value(number)].setActive(false);
        changed.insert(number);
    }
    for (int number : start) {
        if (ruleActive(number)) { continue; } // Preserve pending feedback and trigger edges.
        states_[stateIndexes_.value(number)].setActive(true);
        changed.insert(number);
    }
    return changed;
}

bool WindowColorLogicEngine::toggleRules(int firstRule, int secondRule)
{
    if (firstRule <= 0 || secondRule <= 0 || firstRule == secondRule) { return false; }
    State* first = nullptr;
    State* second = nullptr;
    for (auto& state : states_) {
        if (state.rule.number == firstRule) { first = &state; }
        if (state.rule.number == secondRule) { second = &state; }
    }
    if (!first || !second || (!first->active && !second->active)) { return false; }
    const bool activateSecond = first->active;
    first->setActive(!activateSecond);
    second->setActive(activateSecond);
    return true;
}
bool WindowColorLogicEngine::pending(const WindowLogicTrigger& trigger) const
{
    const auto index = stateIndexes_.constFind(trigger.rule.number);
    return trigger.token && index != stateIndexes_.cend() && states_.at(index.value()).pending == trigger.token;
}
QList<PixelColorTarget> WindowColorLogicEngine::requiredColors(const QString& id) const
{
    const auto input = inputs_.constFind(id);
    if (input == inputs_.cend()) { return {}; }
    // Keep a shared window's targets stable across jumps. Only the last active
    // reader leaving should stop sampling and invalidate the window's sample.
    for (const auto index : input->rules) {
        if (states_.at(index).active) { return input->colors; }
    }
    return {};
}
QList<PixelColorTarget> WindowColorLogicEngine::activeColors(const QString& id) const
{
    // The sampler also prepares inactive jump targets. Only show current readers.
    const auto input = inputs_.constFind(id);
    if (input == inputs_.cend()) { return {}; }
    QList<PixelColorTarget> colors;
    for (const auto index : input->rules) {
        const auto& state = states_.at(index);
        if (!state.active) { continue; }
        for (const auto& [replicaId, condition] : state.conditions) {
            if (replicaId == id && condition && pixelColorValue(condition->target.color).isValid()) {
                colors.append(condition->target);
            }
        }
    }
    // Normalization deduplicates color/tolerance pairs but defaults an empty list to three presets.
    return colors.isEmpty() ? colors : normalizedPixelColorTargets(colors);
}
int WindowColorLogicEngine::triggerCount(int number) const
{
    const auto index = stateIndexes_.constFind(number);
    return index == stateIndexes_.cend() ? 0 : states_.at(index.value()).count;
}
