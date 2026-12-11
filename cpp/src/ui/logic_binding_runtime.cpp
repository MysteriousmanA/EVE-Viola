#include "ui/logic_binding_runtime.h"
#include <algorithm>
#include <utility>
#include "features/color_rule/logic_binding_source.h"
#include "features/color_rule/logic_binding_plan.h"
#include "platform/window_catalog.h"
#include "runtime/window_color_logic_runtime.h"
#include "ui/replica_window.h"

LogicBindingRuntime::LogicBindingRuntime(WindowColorLogicRuntime& logic, QObject* parent)
    : QObject(parent), logic_(logic) {}

LogicBindingRuntime::~LogicBindingRuntime() { stop(); }

bool LogicBindingRuntime::configure(const QList<ColorRule>& rules,
    const QList<LogicBindingConfig>& bindings, const QList<ReplicaConfig>& templates,
    const WindowSnapshot& snapshot, const QHash<QString, ReplicaWindow*>& replicas, bool force,
    const QString& requiredBinding)
{
    QHash<QString, WindowInfo> resolved;
    for (const auto& binding : bindings) {
        if (!snapshot.available) {
            // Only carry forward a previously verified match for this binding.
            // The live replica HWND is still checked below, even during an outage.
            const auto previous = resolved_.constFind(binding.id);
            if (previous != resolved_.cend() && matchesLogicBindingSource(binding, previous.value())) {
                resolved.insert(binding.id, previous.value());
            }
        } else if (const auto* source = resolveLogicBindingSource(binding, snapshot.windows)) {
            resolved.insert(binding.id, *source);
        }
    }
    const auto sourceFor = [&replicas](const QString& id) -> std::uintptr_t {
        const auto* window = replicas.value(id, nullptr);
        return window && !window->isClosing() && window->source() ? window->source()->hwnd : 0;
    };
    if (!force && rules_ == rules && bindings_ == bindings && templates_ == templates
        && enumerationAvailable_ == snapshot.available && resolved_ == resolved && replicas_ == replicas) {
        // A failed thumbnail can recover on the same replica while the catalog
        // stays unchanged. Recheck the sources used by the previous readiness test.
        auto it = checkedSources_.cbegin();
        while (it != checkedSources_.cend() && sourceFor(it.key()) == it.value()) { ++it; }
        if (it == checkedSources_.cend()) {
            return requiredBinding.isEmpty() || bindingWindowIds_.contains(requiredBinding);
        }
    }

    QHash<QString, std::uintptr_t> checkedSources;
    QHash<QString, QString> statuses;
    QHash<QString, QStringList> bindingWindowIds;
    QStringList readyIds;
    QList<QList<ColorRule>> readyChains;
    for (const auto& binding : bindings) {
        if (!binding.enabled) { statuses.insert(binding.id, QStringLiteral("已停用")); continue; }
        if (binding.sourceTitle.isEmpty()) {
            statuses.insert(binding.id, QStringLiteral("待选择源窗口"));
            continue;
        }
        if (!resolved.contains(binding.id)) {
            statuses.insert(binding.id, snapshot.available ? QStringLiteral("源窗口失联或标题不唯一")
                                                           : QStringLiteral("窗口枚举失败，等待刷新"));
            continue;
        }

        auto plan = planLogicBinding(binding, rules, templates, 1);
        if (!plan.error.isEmpty()) { statuses.insert(binding.id, plan.error); continue; }

        const auto source = resolved.value(binding.id);
        bool ready = true;
        QStringList windowIds;
        for (const auto& config : plan.windows) {
            const auto hwnd = sourceFor(config.id);
            checkedSources.insert(config.id, hwnd);
            if (!hwnd || hwnd != source.hwnd) {
                ready = false;
                break;
            }
            windowIds.append(config.id);
        }
        if (!ready) {
            statuses.insert(binding.id, QStringLiteral("关联小窗尚未就绪"));
            continue;
        }

        bindingWindowIds.insert(binding.id, windowIds);
        readyIds.append(binding.id);
        readyChains.append(std::move(plan.rules));
        statuses.insert(binding.id, QStringLiteral("已绑定 · %1 个小窗").arg(plan.windows.size()));
    }

    // A failed shortcut must not replace running rules or invalidate their samples.
    if (!requiredBinding.isEmpty() && !bindingWindowIds.contains(requiredBinding)) { return false; }
    rules_ = rules;
    bindings_ = bindings;
    templates_ = templates;
    resolved_ = std::move(resolved);
    enumerationAvailable_ = snapshot.available;
    replicas_ = replicas;
    checkedSources_ = std::move(checkedSources);
    statuses_ = std::move(statuses);
    bindingWindowIds_ = std::move(bindingWindowIds);
    bindingRuleNumbers_.clear();
    const auto runtimeRules = ruleCompiler_.compile(readyChains);
    for (qsizetype i = 0; i < readyIds.size(); ++i) {
        bindingRuleNumbers_.insert(readyIds.at(i), runtimeRules.chainNumbers.at(i));
    }
    logic_.configure(runtimeRules.rules, runtimeRules.middleClickSwitches);
    for (auto it = bindingWindowIds_.cbegin(); it != bindingWindowIds_.cend(); ++it) {
        for (const auto& windowId : it.value()) {
            auto* window = replicas_.value(windowId, nullptr);
            if (!window) { continue; }
            logic_.attach(windowId, window->colorLogicTarget());
        }
    }
    return true;
}

QSet<int> LogicBindingRuntime::triggeredSources(int fromRule, quintptr source) const
{
    QSet<int> result;
    for (auto it = bindingRuleNumbers_.cbegin(); it != bindingRuleNumbers_.cend(); ++it) {
        if (resolved_.value(it.key()).hwnd != source) { continue; }
        const int current = it->value(fromRule);
        if (current && logic_.ruleTriggered(current)) { result.insert(current); }
    }
    return result;
}

LogicBindingRuntime::Transition LogicBindingRuntime::transition(
    int fromRule, int toRule, quintptr source, const std::optional<QSet<int>>& allowedSources,
    QSet<QString>& endedBindings)
{
    endedBindings.clear();
    const bool legacy = fromRule == kLegacyAnyLogicRule;
    if (!source || fromRule == toRule || toRule < 0 || (fromRule < 0 && !legacy)
        || (legacy && !toRule)) { return Transition::Ignored; }
    QSet<int> stop;
    QSet<int> start;
    QStringList affected;
    // Match the actual running rules, which can differ from the saved entry
    // after a jump. Check live windows too, in case a source has rebound.
    for (auto it = bindingRuleNumbers_.cbegin(); it != bindingRuleNumbers_.cend(); ++it) {
        if (resolved_.value(it.key()).hwnd != source) { continue; }
        const int target = it->value(toRule);
        const int current = it->value(fromRule);
        if (!target && !current) { continue; }
        const auto ids = bindingWindowIds_.value(it.key());
        const auto matches = [&](const QString& id) {
            const auto* window = replicas_.value(id);
            return window && !window->isClosing() && window->source() && window->source()->hwnd == source;
        };
        if (ids.isEmpty() || !std::ranges::all_of(ids, matches)) { continue; }
        if (legacy) {
            // The old target-only shortcut selected one rule within a running chain.
            for (int number : *it) {
                if (!logic_.ruleActive(number)) { continue; }
                if (number != target) { stop.insert(number); }
                start.insert(target);
            }
            continue;
        }
        if (current && (!allowedSources || allowedSources->contains(current)) && logic_.ruleActive(current)) {
            stop.insert(current);
            affected.append(it.key());
        }
        if (target) { start.insert(target); }
    }
    if (fromRule > 0 && stop.isEmpty()) { return Transition::Ignored; }
    if (toRule && start.isEmpty()) {
        return legacy ? Transition::Ignored : Transition::MissingTarget;
    }
    logic_.transitionRules(stop, start);
    for (const auto& id : affected) {
        const auto numbers = bindingRuleNumbers_.value(id);
        if (std::ranges::none_of(numbers, [this](int number) { return logic_.ruleActive(number); })) {
            endedBindings.insert(id);
        }
    }
    return Transition::Applied;
}

QList<ReplicaWindow*> LogicBindingRuntime::windowsForBinding(const QString& id) const
{
    QList<ReplicaWindow*> result;
    for (const auto& windowId : bindingWindowIds_.value(id)) {
        if (auto* window = replicas_.value(windowId, nullptr)) { result.append(window); }
    }
    return result;
}

void LogicBindingRuntime::stop()
{
    bindingWindowIds_.clear();
    bindingRuleNumbers_.clear();
    replicas_.clear();
    checkedSources_.clear();
    statuses_.clear();
    rules_.clear();
    bindings_.clear();
    templates_.clear();
    resolved_.clear();
    logic_.configure({});
}
