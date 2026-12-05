#include "features/color_rule/window_color_logic_engine.h"
#include "features/color_rule/trigger_condition.h"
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
                state.conditions.append(parseTriggerCondition(condition.expression));
            }
            updated.append(std::move(state));
        }
    }
    states_ = std::move(updated);
    stateIndexes_.clear();
    inputs_.clear();
    for (qsizetype i = 0; i < states_.size(); ++i) {
        const auto& rule = states_.at(i).rule;
        if (!stateIndexes_.contains(rule.number)) { stateIndexes_.insert(rule.number, i); }
        // Include inactive rules too. A jump or toggle can enable them without
        // reconfiguration. Preserve rule order and visit each rule once per sample.
        for (const auto& c : rule.windowConditions) {
            if (c.replicaId.isEmpty() || c.isEmpty() || !pixelColorValue(c.pixel).isValid()) { continue; }
            auto& input = inputs_[c.replicaId];
            if (input.rules.isEmpty() || input.rules.last() != i) { input.rules.append(i); }
            const PixelColorTarget target{c.pixel, c.tolerance};
            if (!input.colors.contains(target)) { input.colors.append(target); }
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

bool WindowColorLogicEngine::conditionMet(const State& state, qint64 now) const
{
    if (!state.active || state.rule.windowConditions.isEmpty()) { return false; }
    const bool any = state.rule.triggerConditionRelation == TriggerConditionRelation::Or;
    qsizetype index = 0;
    for (const auto& condition : state.rule.windowConditions) {
        const auto& parsed = state.conditions.at(index++);
        const auto sample = samples_.constFind(condition.replicaId);
        bool met = false;
        if (!condition.replicaId.isEmpty() && !condition.isEmpty()
            && sample != samples_.cend() && now < sample->expiresAt) {
            const auto count = sample->statistics.count({condition.pixel, condition.tolerance});
            met = count >= 0 && parsed && !parsed->isEmpty()
                && evaluateTriggerCondition(*parsed, static_cast<double>(count));
        }
        if (any && met) { return true; }
        if (!any && !met) { return false; }
    }
    return !any;
}

void WindowColorLogicEngine::refreshConditions(qint64 now)
{
    for (auto& state : states_) {
        const bool met = conditionMet(state, now);
        if (!met) { state.met = false; state.replay = false; }
    }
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
        const bool met = conditionMet(state, now);
        const bool trigger = met && !state.pending && (!state.met || state.replay);
        state.met = met;
        if (!met) { state.replay = false; }
        if (trigger) {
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
        state.met = false; state.replay = false; state.pending = 0;
    }
}

void WindowColorLogicEngine::complete(quint64 token, bool succeeded)
{
    int jump = 0;
    for (auto& state : states_) {
        if (!token || state.pending != token) { continue; }
        state.pending = 0;
        if (!succeeded || !state.met) { state.replay = false; return; }
        if (state.rule.postTriggerAction == PostTriggerAction::Loop) { state.replay = state.met; }
        if (state.rule.postTriggerAction == PostTriggerAction::Jump) {
            jump = state.rule.jumpToRule;
            state.active = false;
            state.met = false;
        }
        break;
    }
    if (jump > 0) {
        for (auto& state : states_) {
            if (state.rule.number == jump) { state.active = true; state.met = false; state.replay = false; }
        }
    }
}
void WindowColorLogicEngine::suppress(quint64 token) { complete(token, false); }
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
    for (State* state : {first, second}) {
        state->active = state == second ? activateSecond : !activateSecond;
        state->met = false;
        state->replay = false;
        state->pending = 0;
    }
    return true;
}
bool WindowColorLogicEngine::pending(quint64 token) const
{
    for (const auto& state : states_) { if (token && state.pending == token) { return true; } }
    return false;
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
int WindowColorLogicEngine::triggerCount(int number) const
{
    const auto index = stateIndexes_.constFind(number);
    return index == stateIndexes_.cend() ? 0 : states_.at(index.value()).count;
}
