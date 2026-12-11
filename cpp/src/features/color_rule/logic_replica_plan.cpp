#include "features/color_rule/logic_replica_plan.h"

#include "features/color_rule/logic_binding_plan.h"
#include "features/color_rule/logic_binding_source.h"

LogicReplicaPlan planLogicReplicas(
    const QList<ReplicaConfig>& configurations, const QList<LogicBindingConfig>& bindings,
    const QList<ColorRule>& rules, const QList<ReplicaConfig>& templates,
    const QList<WindowInfo>& sources, const QMultiHash<QString, WindowInfo>& activeSources,
    QPoint initialPosition, bool createMissing)
{
    LogicReplicaPlan result{configurations, bindings, {}, {}};
    auto& synchronized = result.configurations;
    QHash<QString, int> indexById;
    for (int index = 0; index < synchronized.size(); ++index) {
        if (!synchronized[index].id.isEmpty()) { indexById.insert(synchronized[index].id, index); }
    }

    int positionIndex = synchronized.size();
    for (auto& binding : result.bindings) {
        if (!binding.enabled) { continue; }
        // Wait for the source so adding a row cannot create a redundant placeholder.
        if (binding.sourceTitle.isEmpty() && binding.windowIds.isEmpty()) { continue; }
        auto unassigned = binding;
        unassigned.windowIds.clear();
        const auto plan = planLogicBinding(unassigned, rules, templates, 1);
        if (!plan.error.isEmpty()) { continue; }

        const auto* chosen = resolveLogicBindingSource(binding, sources);
        const bool sourceResolved = chosen != nullptr;

        for (auto window : plan.windows) {
            const auto templateId = window.id.mid(QStringLiteral("logic:%1:").arg(binding.id).size());
            const auto previousId = binding.windowIds.value(templateId, window.id);
            const auto compatible = [&](const ReplicaConfig& candidate, bool allowUnbound) {
                if (candidate.sourceTitle != binding.sourceTitle
                    && !(allowUnbound && candidate.sourceTitle.isEmpty())) { return false; }
                for (auto it = activeSources.constFind(candidate.id);
                     it != activeSources.cend() && it.key() == candidate.id; ++it) {
                    if (it->title != binding.sourceTitle
                        || it->processName.compare(binding.sourceProcessName, Qt::CaseInsensitive) != 0) {
                        return false;
                    }
                }
                bool knownPreset = false;
                for (const auto& other : result.bindings) {
                    for (auto it = other.windowIds.cbegin(); it != other.windowIds.cend(); ++it) {
                        if (it.value() != candidate.id) { continue; }
                        if (it.key() != templateId) { return false; }
                        knownPreset = true;
                        if (other.id != binding.id && candidate.sourceTitle.isEmpty()
                            && other.sourceTitle != binding.sourceTitle) { return false; }
                    }
                }
                // Keep explicit logic ownership, but never infer it for a custom row.
                if (candidate.customRegion) { return knownPreset; }
                if (!knownPreset && !candidate.regionPresetId.isEmpty()) {
                    if (candidate.regionPresetId != window.regionPresetId) { return false; }
                    knownPreset = candidate.id.startsWith(QStringLiteral("logic:"));
                }
                if (!knownPreset && candidate.id.startsWith(QStringLiteral("logic:"))) {
                    if (!candidate.id.endsWith(QStringLiteral(":") + templateId)) { return false; }
                    knownPreset = true;
                }
                return knownPreset || candidate.capturedRegion == window.capturedRegion;
            };
            int reuse = -1;
            // Keep a saved association even after the user fine-tunes its rectangle.
            const auto previous = indexById.constFind(previousId);
            if (previous != indexById.cend() && compatible(synchronized.at(*previous), false)) {
                reuse = *previous;
            }
            for (int index = 0; reuse < 0 && index < synchronized.size(); ++index) {
                if (compatible(synchronized.at(index), false)) { reuse = index; }
            }
            if (reuse < 0 && previous != indexById.cend()
                && compatible(synchronized.at(*previous), true)) { reuse = *previous; }
            for (int index = 0; reuse < 0 && index < synchronized.size(); ++index) {
                if (compatible(synchronized.at(index), true)) { reuse = index; }
            }
            // Startup refreshes can run before saved windows have been restored.
            // Keep their saved associations until materialization is requested.
            if (reuse < 0 && !createMissing) { continue; }
            if (reuse >= 0) {
                window.id = synchronized.at(reuse).id;
            } else if (indexById.contains(window.id)) {
                // A different source still uses this instance's original window.
                window.id = QStringLiteral("logic:%1:%2:%3").arg(binding.id,
                    QUuid::createUuid().toString(QUuid::WithoutBraces), templateId);
            }
            binding.windowIds.insert(templateId, window.id);
            const auto existing = indexById.constFind(window.id);
            if (existing == indexById.cend()) {
                window.visible = true;
                window.position = initialPosition + QPoint((positionIndex % 10) * 24,
                    (positionIndex % 10) * 24);
                window.sourceTitle = binding.sourceTitle;
                indexById.insert(window.id, synchronized.size());
                synchronized.append(window);
                ++positionIndex;
            } else {
                const auto targets = window.statisticsColors;
                window = synchronized.at(existing.value());
                window.statisticsColors = targets;
                window.sourceTitle = binding.sourceTitle;
                synchronized[existing.value()] = window;
            }
            result.required.insert(window.id, window);
            if (sourceResolved) { result.selectedSources.insert(window.id, *chosen); }
        }
    }
    return result;
}

LogicReplicaRestorePlan planLogicReplicaRestore(
    const LogicReplicaPlan& plan, const QSet<QString>& activeIds,
    const QList<ReplicaConfig>& dormant, bool restoreWithGame, bool createMissing)
{
    LogicReplicaRestorePlan result;
    QSet<QString> dormantIds;
    for (const auto& saved : dormant) {
        dormantIds.insert(saved.id);
        const auto required = plan.required.constFind(saved.id);
        if (required == plan.required.cend()) {
            result.dormant.append(saved);
            continue;
        }
        if (activeIds.contains(saved.id)) { continue; }
        if (restoreWithGame && !required->sourceTitle.isEmpty()
            && !plan.selectedSources.contains(saved.id)) {
            result.dormant.append(*required);
        } else {
            result.toRestore.append(*required);
        }
    }

    if (createMissing) {
        for (auto it = plan.required.cbegin(); it != plan.required.cend(); ++it) {
            if (activeIds.contains(it.key()) || dormantIds.contains(it.key())) { continue; }
            if (restoreWithGame && !it->sourceTitle.isEmpty()
                && !plan.selectedSources.contains(it.key())) {
                result.dormant.append(it.value());
            } else {
                result.toRestore.append(it.value());
            }
        }
    }
    return result;
}
