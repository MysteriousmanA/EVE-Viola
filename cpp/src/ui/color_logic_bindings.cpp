#include "ui/color_logic_coordinator.h"
#include "config/logic_binding_keys.h"
#include "features/color_rule/logic_binding_plan.h"
#include "features/color_rule/logic_binding_source.h"
#include "features/replica/replica_controller.h"
#include "ui/pages/logic_list/logic_list_page.h"
#include "ui/replica_registry.h"
#include "ui/replica_restore_coordinator.h"
#include "ui/replica_window.h"
#include "platform/window_catalog.h"
#include <QHash>
#include <QScopedValueRollback>
#include <algorithm>
#include <utility>

QWidget* ColorLogicCoordinator::buildLogicListPage()
{
    auto* page = new LogicListPage;
    const auto render = [this, page] {
        page->setConfiguration(config_.colorRules, config_.logicBindings, displayedSources_, bindings_.statuses());
    };
    connect(this, &ColorLogicCoordinator::bindingViewChanged, page, render);
    const auto changed = [this] {
        // Withdraw sampling before the event loop can dispatch another batch.
        refreshBindings(false, true);
        emit bindingsEdited();
    };
    connect(page, &LogicListPage::addForSourcesRequested, this,
        [this, changed](int number, const QList<WindowInfo>& sources) {
            const auto before = config_.logicBindings.size();
            auto owners = logicBindingOwners(config_.logicBindings);
            for (const auto& source : sources) {
                const LogicBindingKey key{number, logicAccountKey(source.title, source.processName)};
                if (source.title.isEmpty() || owners.contains(key)) { continue; }
                owners.insert(key, config_.logicBindings.size());
                LogicBindingConfig binding;
                binding.ruleNumber = number;
                binding.sourceTitle = source.title;
                binding.sourceProcessName = source.processName;
                config_.logicBindings.append(binding);
            }
            if (config_.logicBindings.size() != before) { changed(); }
        });
    connect(page, &LogicListPage::removeRequested, this, [this, changed](const QString& id) {
        config_.logicBindings.removeIf([&](const auto& binding) { return binding.id == id; }); changed();
    });
    connect(page, &LogicListPage::sourceChanged, this,
        [this, changed](const QString& id, const WindowInfo& source) {
            const auto owners = logicBindingOwners(config_.logicBindings);
            for (auto& binding : config_.logicBindings) {
                if (binding.id != id) { continue; }
                const LogicBindingKey key{binding.ruleNumber, logicAccountKey(source.title, source.processName)};
                if (owners.contains(key)) { return; }
                binding.sourceTitle = source.title;
                binding.sourceProcessName = source.processName;
                changed();
                return;
            }
        });
    connect(page, &LogicListPage::enabledChanged, this,
        [this, changed](const QString& id, bool enabled) {
            for (auto& binding : config_.logicBindings) { if (binding.id == id) { binding.enabled = enabled; break; } }
            changed();
        });
    connect(page, &LogicListPage::refreshRequested, this, [this] { refreshBindings(true); });
    render();
    return page;
}

void ColorLogicCoordinator::setAccountEnabled(const QString& title, bool enabled)
{
    if (title.isEmpty()) { return; }
    disabledAccounts_.removeAll(title);
    if (!enabled) { disabledAccounts_.append(title); }
    refreshBindings();
}

void ColorLogicCoordinator::applyShortcut(int fromRule, int toRule, quintptr source, bool requireTriggered)
{
    if (stopped_ || refreshing_ || restore_.inProgress()) { return; }
    using Transition = LogicBindingRuntime::Transition;
    // Adding a target can change a shared window's sampled colors and invalidate
    // its last sample. Keep the matches from this press, but recheck live bindings.
    std::optional<QSet<int>> allowedSources;
    if (requireTriggered && fromRule > 0) {
        allowedSources = bindings_.triggeredSources(fromRule, source);
        if (allowedSources->isEmpty()) { return; }
    }
    QSet<QString> ended;
    auto result = bindings_.transition(fromRule, toRule, source, allowedSources, ended);
    if (result == Transition::Ignored) { return; }

    bool bindingsChanged = false;
    std::optional<WindowSnapshot> snapshot;
    if (result == Transition::MissingTarget) {
        // Starting an independent rule uses the same binding and window setup
        // as the logic list. Keep the source running until the target is ready.
        snapshot = catalog_.snapshot(true);
        if (!snapshot->available) { return; }
        const auto& sources = snapshot->windows;
        const auto account = std::ranges::find(sources, source, &WindowInfo::hwnd);
        if (account == sources.end() || account->title.isEmpty()
            || disabledAccounts_.contains(account->title)) { return; }
        LogicBindingConfig target;
        target.ruleNumber = toRule;
        target.sourceTitle = account->title;
        target.sourceProcessName = account->processName;
        if (!resolveLogicBindingSource(target, sources)
            || !planLogicBinding(target, config_.colorRules, regionTemplates(), 1).error.isEmpty()) {
            return;
        }
        auto proposed = config_.logicBindings;
        const int existing = logicBindingOwners(proposed).value(logicBindingKey(target), -1);
        if (existing >= 0) { proposed[existing].enabled = true; }
        else { proposed.append(target); }
        const QString required = existing >= 0 ? proposed.at(existing).id : target.id;
        const QScopedValueRollback refreshing(refreshing_, true);
        bool applied;
        {
            const QScopedValueRollback preparing(preparingShortcut_, true);
            applied = restore_.tryBindings(*snapshot, std::move(proposed), [&] {
                if (!configureRuntime(*snapshot, true, required)) { return false; }
                return bindings_.transition(fromRule, toRule, source, allowedSources, ended)
                    == Transition::Applied;
            });
        }
        if (applied) { refreshReplicaTargets(); }
        else { configureRuntime(*snapshot, false); }
        displayedSources_ = snapshot->windows;
        emit bindingViewChanged();
        if (!applied) { return; }
        bindingsChanged = true;
    }

    // A jump within the same binding keeps its entry rule. Only disable a
    // binding when the shortcut ended its last active rule.
    if (!ended.isEmpty()) {
        for (auto& binding : config_.logicBindings) {
            if (ended.contains(binding.id)) { binding.enabled = false; }
        }
        if (snapshot) { applySnapshot(*snapshot); }
        else { refreshBindings(); }
        bindingsChanged = true;
    }
    if (bindingsChanged) {
        emit bindingsEdited();
    }
}

void ColorLogicCoordinator::refreshBindings(bool force, bool createMissing)
{
    if (restore_.inProgress() || refreshing_ || stopped_) { return; }
    applySnapshot(catalog_.snapshot(force), createMissing, force);
}

void ColorLogicCoordinator::applySnapshot(const WindowSnapshot& snapshot, bool createMissing, bool force)
{
    if (restore_.inProgress() || refreshing_ || stopped_) { return; }
    const QScopedValueRollback guard(refreshing_, true);
    restore_.synchronizeLiveBindings(snapshot, createMissing);
    configureRuntime(snapshot, force);
    displayedSources_ = snapshot.windows;
    emit bindingViewChanged();
}

bool ColorLogicCoordinator::configureRuntime(
    const WindowSnapshot& snapshot, bool force, const QString& requiredBinding)
{
    QHash<QString, ReplicaWindow*> replicas;
    for (const auto id : replicas_.ids()) {
        auto* window = registry_.window(id);
        const auto config = replicas_.desiredConfig(id);
        if (window && !config.id.isEmpty()) { replicas.insert(config.id, window); }
    }
    auto effectiveBindings = config_.logicBindings;
    for (auto& binding : effectiveBindings) {
        if (disabledAccounts_.contains(binding.sourceTitle)) { binding.enabled = false; }
    }
    return bindings_.configure(config_.colorRules, effectiveBindings,
        regionTemplates(), snapshot, replicas, force, requiredBinding);
}
