#include "runtime/window_color_logic_runtime.h"
#include "features/color_rule/window_color_logic_visuals.h"
#include <utility>
#include <QScopedValueRollback>
#include <algorithm>
#include <limits>

namespace {
// Separate request owners from runtime replica IDs.
quint64 requestOwner(quint64 token) { return (quint64{1} << 63) | token; }
}
WindowColorLogicRuntime::WindowColorLogicRuntime(AudioFeedbackManager& audio, QObject* parent)
    : QObject(parent), feedback_(audio)
{
    clock_.start();
    timer_.setSingleShot(true);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &WindowColorLogicRuntime::refresh);
}
void WindowColorLogicRuntime::configure(const QList<ColorRule>& rules,
    const QHash<QString, QPair<int, int>>& middleClickSwitches)
{
    if (rules == rules_ && middleClickSwitches == middleClickSwitches_) { return; }
    // Catalog changes must not cancel feedback or rearm unchanged rules.
    for (auto token : pending_.keys()) {
        if (!rules.contains(pending_.value(token).rule)) { cancel(token); }
    }
    for (const auto& previous : rules_) {
        if (!rules.contains(previous)) {
            triggeredRules_.remove(previous.number);
            accountTriggerHistory_.remove(previous.number);
        }
    }
    rules_ = rules;
    middleClickSwitches_ = middleClickSwitches;
    engine_.configure(rules, true);
    syncSampling();
    refresh();
}
void WindowColorLogicRuntime::syncSampling(const QString& id, ReplicaColorLogicTarget* target)
{
    const bool paused = stopped_ || !mode_.monitorsRules();
    target->setRequiredColors(paused ? QList<PixelColorTarget>{} : engine_.requiredColors(id));
    emit target->activeColorsUpdated(paused ? QList<PixelColorTarget>{} : engine_.activeColors(id));
}
void WindowColorLogicRuntime::syncSampling()
{
    // Changing targets synchronously invalidates samples. Refresh borders and
    // timers once after all affected windows have updated their registrations.
    const QScopedValueRollback guard(batchingRefresh_, true);
    for (auto it = targets_.cbegin(); it != targets_.cend(); ++it) {
        if (it.value()) { syncSampling(it.key(), it.value()); }
    }
}
void WindowColorLogicRuntime::attach(const QString& id, ReplicaColorLogicTarget* target)
{
    if (id.isEmpty() || !target || target->isClosing() || targets_.value(id) == target) { return; }
    const auto previousId = idForTarget(target);
    if (!previousId.isEmpty()) { detach(previousId); }
    if (targets_.contains(id)) { detach(id); }
    targets_.insert(id, target);
    target->enableSharedLogic();
    syncSampling(id, target);
    connect(target, &ReplicaColorLogicTarget::statisticsAvailable, this,
        [this, id](const PixelStatistics& statistics) { observe(id, statistics); });
    connect(target, &ReplicaColorLogicTarget::statisticsUnavailable, this, [this, id] { invalidate(id); });
    // Source invalidation precedes rebinding. Recheck account labels once the new HWND is known.
    connect(target, &ReplicaColorLogicTarget::sourceChanged, this, &WindowColorLogicRuntime::refresh);
    connect(target, &ReplicaColorLogicTarget::toggleRequested, this,
        [this, id] { toggleRulesForWindow(id); });
    connect(target, &ReplicaColorLogicTarget::closed, this, [this, id] { detach(id); });
    connect(target, &QObject::destroyed, this, [this, id] {
        targets_.remove(id);
        invalidate(id);
    });
    refresh();
}
QString WindowColorLogicRuntime::idForTarget(const ReplicaColorLogicTarget* target) const
{
    for (auto it = targets_.cbegin(); it != targets_.cend(); ++it) {
        if (it.value() == target) { return it.key(); }
    }
    return {};
}
void WindowColorLogicRuntime::detach(const QString& id)
{
    if (auto target = targets_.take(id)) {
        disconnect(target, nullptr, this, nullptr);
        target->clearPopups();
        if (!target->isClosing()) { target->setRequiredColors({}); }
        emit target->activeColorsUpdated({});
        target->applyVisualState({});
    }
    invalidate(id);
}
void WindowColorLogicRuntime::observe(const QString& id, const PixelStatistics& statistics)
{
    if (stopped_ || !mode_.monitorsRules() || !engine_.watches(id)) { return; }
    const auto now = clock_.elapsed();
    // Cancel expired feedback before a late sample can make its condition true again.
    if (scheduledExpiry_ && now >= *scheduledExpiry_) {
        refresh();
        if (stopped_ || !mode_.monitorsRules()) { return; }
    }
    const auto target = targets_.value(id);
    if (!target || target->statisticsIntervalMs() <= 0) { return; }
    const auto triggers = engine_.observe(id, statistics, now,
        qMax(3000, target->statisticsIntervalMs() * 2), !mode_.executesRules());
    // Publish every detected trigger before any feedback can finish, jump state,
    // or synchronously notify observers.
    for (const auto& trigger : triggers) {
        if (const auto hwnd = sourceForReplica(trigger.rule.targetReplicaId)) {
            accountTriggerHistory_.record(trigger.rule, *hwnd, clock_.elapsed());
        }
    }
    if (!triggers.isEmpty()) { refreshAccountTriggers(); }
    {
        const QScopedValueRollback guard(batchingRefresh_, true);
        for (const auto& trigger : triggers) {
            // A synchronous observer may have paused or reconfigured the rules.
            if (stopped_ || !engine_.pending(trigger)) { continue; }
            const auto triggerTarget = targets_.value(trigger.rule.targetReplicaId);
            if (!triggerTarget || !triggerTarget->sourceHandle()) { engine_.suppress(trigger.token); continue; }
            if (!mode_.executesRules()) {
                triggerTarget->notifyTrigger(trigger.rule.definitionNumber > 0
                    ? trigger.rule.definitionNumber : trigger.rule.number);
                engine_.suppress(trigger.token);
                continue;
            }
            triggeredRules_.remove(trigger.rule.number);
            pending_.insert(trigger.token, {trigger.rule, trigger.rule.targetReplicaId});
            execute(trigger.token);
        }
    }
    refresh();
}
void WindowColorLogicRuntime::invalidate(const QString& id)
{
    for (auto token : pending_.keys()) {
        if (pending_.value(token).target == id) { cancel(token); }
    }
    engine_.invalidate(id, clock_.elapsed());
    refresh();
}
std::optional<quintptr> WindowColorLogicRuntime::sourceForReplica(const QString& id) const
{
    const auto target = targets_.value(id);
    return target ? target->sourceHandle() : std::nullopt;
}
void WindowColorLogicRuntime::refreshAccountTriggers()
{
    if (stopped_ || !mode_.monitorsRules()) {
        accountTriggerHistory_.clearRecords();
    }
    if (accountTriggerHistory_.updateLabels(rules_, clock_.elapsed(),
            [this](const QString& id) { return sourceForReplica(id); })) {
        emit accountTriggersChanged(accountTriggerHistory_.labels());
    }
}
void WindowColorLogicRuntime::refresh()
{
    // Synchronous feedback completion can call refresh once per trigger.
    // Publish the final state once after the whole sample has been dispatched.
    if (batchingRefresh_) { return; }
    engine_.expire(clock_.elapsed());
    refreshAccountTriggers();
    for (auto token : pending_.keys()) {
        const auto pending = pending_.value(token);
        if (!engine_.conditionMet(pending.rule.number, clock_.elapsed())
            || !sourceForReplica(pending.target)) { cancel(token); }
    }
    for (int number : triggeredRules_.values()) {
        if (!engine_.conditionMet(number, clock_.elapsed())) { triggeredRules_.remove(number); }
    }
    QHash<QString, WindowColorLogicVisualState> visuals;
    if (!stopped_ && mode_.executesRules()) {
        visuals = windowColorLogicVisuals(rules_, triggeredRules_,
            [this](int number) { return engine_.ruleActive(number); });
    }
    for (auto it = targets_.cbegin(); it != targets_.cend(); ++it) {
        if (it.value()) {
            it.value()->applyVisualState(visuals.value(it.key()));
        }
    }
    scheduleExpiry();
}
void WindowColorLogicRuntime::scheduleExpiry()
{
    auto next = engine_.nextExpiry();
    const auto accountExpiry = accountTriggerHistory_.nextExpiry();
    if (accountExpiry && (!next || *accountExpiry < *next)) {
        next = accountExpiry;
    }
    if (stopped_ || !next) {
        timer_.stop();
        scheduledExpiry_.reset();
        return;
    }
    if (timer_.isActive() && scheduledExpiry_ == next) { return; }
    scheduledExpiry_ = next;
    const auto delay = std::clamp<qint64>(*next - clock_.elapsed(), 0, std::numeric_limits<int>::max());
    timer_.start(static_cast<int>(delay));
}
void WindowColorLogicRuntime::transitionRules(const QSet<int>& stop, const QSet<int>& start)
{
    if (stopped_) { return; }
    const auto changed = engine_.transitionRules(stop, start);
    if (changed.isEmpty()) { return; }
    for (auto token : pending_.keys()) {
        if (changed.contains(pending_.value(token).rule.number)) { cancel(token); }
    }
    triggeredRules_.subtract(changed);
    syncSampling();
    refresh();
}

void WindowColorLogicRuntime::toggleRulesForWindow(const QString& id)
{
    const auto pair = middleClickSwitches_.value(id);
    if (pair.first <= 0 || pair.second <= 0) { return; }
    for (auto token : pending_.keys()) {
        const int number = pending_.value(token).rule.number;
        if (number == pair.first || number == pair.second) { cancel(token); }
    }
    triggeredRules_.remove(pair.first);
    triggeredRules_.remove(pair.second);
    if (engine_.toggleRules(pair.first, pair.second)) {
        syncSampling();
        refresh();
    }
}
void WindowColorLogicRuntime::execute(quint64 token)
{
    auto it = pending_.find(token);
    if (it == pending_.end() || it->executing) { return; }
    const auto pending = it.value();
    const auto target = targets_.value(pending.target);
    if (!target || !target->sourceHandle() || !engine_.conditionMet(pending.rule.number, clock_.elapsed())) {
        cancel(token); return;
    }
    it->executing = true;
    triggeredRules_.insert(pending.rule.number);
    target->announceTrigger(pending.rule.definitionNumber > 0
        ? pending.rule.definitionNumber : pending.rule.number);
    if (!pending_.contains(token)) { return; }
    if (!target || target->isClosing()) { cancel(token); return; }

    const auto result = feedback_.start(
        {pending.rule.triggerFeedback, requestOwner(token), token, pending.rule.triggerFeedbackAudio},
        [target, token](std::function<void()> completed) {
            return target->showPopup(token, std::move(completed));
        },
        [guard = QPointer(this), token](bool success) {
            if (guard) { guard->finish(token, success); }
        });
    if (result != ColorLogicFeedback::Result::Pending) {
        finish(token, result == ColorLogicFeedback::Result::Completed);
    }
}
void WindowColorLogicRuntime::finish(quint64 token, bool success)
{
    if (!pending_.contains(token)) { return; }
    if (!engine_.conditionMet(pending_.value(token).rule.number, clock_.elapsed())) {
        cancel(token);
        refresh();
        return;
    }
    const auto completed = pending_.take(token);
    if (completed.rule.postTriggerAction == PostTriggerAction::ReverseWait) {
        triggeredRules_.remove(completed.rule.number);
    }
    engine_.complete(token, success);
    if (success && completed.rule.postTriggerAction == PostTriggerAction::Jump) { syncSampling(); }
    refresh();
}
void WindowColorLogicRuntime::cancel(quint64 token)
{
    if (!pending_.contains(token)) { return; }
    const auto pending = pending_.take(token);
    engine_.suppress(token);
    triggeredRules_.remove(pending.rule.number);
    feedback_.cancelAudio(requestOwner(token), token);
    if (auto target = targets_.value(pending.target)) { target->cancelPopup(token); }
}
void WindowColorLogicRuntime::setMode(DesktopPetMode mode)
{
    if (mode_ == mode) { return; }
    const bool samplingChanged = mode_.monitorsRules() != mode.monitorsRules();
    const bool executionChanged = mode_.executesRules() != mode.executesRules();
    mode_ = mode;
    // Changing appearance, delivery channels or automatic activation leaves
    // matching edges, rate limits and in-flight feedback intact.
    if (!samplingChanged && !executionChanged) { return; }
    for (auto token : pending_.keys()) { cancel(token); }
    triggeredRules_.clear();
    engine_.resetObservations();
    if (samplingChanged) { syncSampling(); }
    refresh();
}
void WindowColorLogicRuntime::stop()
{
    stopped_ = true;
    timer_.stop();
    for (auto token : pending_.keys()) { cancel(token); }
    syncSampling();
    refresh();
}
