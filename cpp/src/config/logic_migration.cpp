#include "config/logic_migration.h"
#include "config/region_reference.h"
#include "features/color_rule/logic_binding_plan.h"
#include <QHash>
#include <QSet>
#include <utility>

namespace {
const auto namedPrefix = QStringLiteral("region-preset:");
using RegionReference::idPrefix;
using RegionReference::missingPrefix;

template<typename Migrate>
void migrateRuleReferences(ColorRule& rule, Migrate migrate)
{
    migrate(rule.triggerCondition1.replicaId);
    migrate(rule.triggerCondition2.replicaId);
    for (auto& condition : rule.windowConditions) { migrate(condition.replicaId); }
    migrate(rule.targetReplicaId);
    for (auto& setting : rule.windowSwitches) { migrate(setting.replicaId); }
}

QString existingRegionReference(const ReplicaConfig& window, const QList<RegionPreset>& presets)
{
    if (window.customRegion) { return {}; }
    if (!window.regionPresetId.isEmpty()) {
        return window.regionPresetId.startsWith(missingPrefix)
            ? window.regionPresetId : idPrefix + window.regionPresetId;
    }
    for (const auto& preset : presets) {
        if (preset.region == window.capturedRegion) { return logicRegionPresetId(preset); }
    }
    return {};
}
} // namespace

void migrateNamedRegionReferences(AppConfig& config)
{
    QHash<QString, QString> byName;
    for (const auto& preset : std::as_const(config.regionPresets)) {
        byName.insert(preset.name, logicRegionPresetId(preset));
    }
    const auto names = logicRegionPresetNames(config.regionPresets);
    const auto resolveName = [&](const QString& name) -> QString {
        const auto exact = byName.constFind(name);
        if (exact != byName.cend()) { return exact.value(); }
        // The old window selector matched names case-insensitively.
        QString match;
        for (auto it = byName.cbegin(); it != byName.cend(); ++it) {
            if (it.key().compare(name, Qt::CaseInsensitive) != 0) { continue; }
            if (!match.isEmpty()) { return missingPrefix + name; }
            match = it.value();
        }
        return match.isEmpty() ? missingPrefix + name : match;
    };
    QHash<QString, QString> legacyReferences;
    const auto resolve = [&](const QString& reference) {
        if (!reference.startsWith(namedPrefix)) { return reference; }
        const auto name = reference.mid(namedPrefix.size());
        const auto id = resolveName(name);
        legacyReferences.insert(reference, id);
        return id;
    };
    for (auto& rule : config.colorRules) {
        migrateRuleReferences(rule, [&](QString& id) { id = resolve(id); });
    }

    // Window IDs are also used by saved layouts and size locks. Keep those IDs
    // intact, including the old generated IDs that still contain a preset name.
    const auto migrateBindings = [&](QList<LogicBindingConfig>& bindings) {
        QHash<QString, QString> ownership;
        for (auto& binding : bindings) {
            for (const auto& key : binding.windowIds.keys()) {
                const auto reference = resolve(key);
                if (key == reference) { continue; }
                const auto windowId = binding.windowIds.take(key);
                if (!binding.windowIds.contains(reference)) { binding.windowIds.insert(reference, windowId); }
                ownership.insert(binding.windowIds.value(reference), reference);
            }
        }
        return ownership;
    };
    const auto ownership = migrateBindings(config.logicBindings);
    std::array<QHash<QString, QString>, kPresetCount> savedOwnership;
    for (int index = 0; index < kPresetCount; ++index) {
        auto& bindings = config.presets[index].logicBindings;
        if (bindings) { savedOwnership[index] = migrateBindings(*bindings); }
    }

    const auto migrateWindows = [&](QList<ReplicaConfig>& windows, const QHash<QString, QString>& owners,
                                    QList<LogicBindingConfig>* bindings) {
        for (auto& window : windows) {
            if (window.customRegion) { continue; }
            if (!window.regionPresetId.isEmpty()) {
                window.regionPresetName = names.value(idPrefix + window.regionPresetId, window.regionPresetName);
                continue;
            }
            const auto marker = window.id.startsWith(QStringLiteral("logic:"))
                ? window.id.indexOf(QStringLiteral(":") + namedPrefix) : -1;
            auto reference = owners.value(window.id);
            // A generated ID can outlive a rename or an explicit deselection.
            // Only interpret its name while migrating the old reference.
            if (reference.isEmpty() && marker >= 0) {
                reference = legacyReferences.value(window.id.mid(marker + 1));
            }
            if (reference.isEmpty() && !window.regionPresetName.isEmpty()) {
                const auto name = window.regionPresetName;
                reference = resolveName(name);
            }
            if (!reference.startsWith(idPrefix) && !reference.startsWith(missingPrefix)) { continue; }
            window.regionPresetId = reference.startsWith(idPrefix) ? reference.mid(idPrefix.size()) : reference;
            window.regionPresetName = reference.startsWith(missingPrefix)
                ? reference.mid(missingPrefix.size()) : names.value(reference, window.regionPresetName);
            if (marker < 0 || !bindings) { continue; }
            // Older caches used the generated ID implicitly, without a windowIds entry.
            for (auto& binding : *bindings) {
                if (window.id.left(marker) == QStringLiteral("logic:") + binding.id
                    && !binding.windowIds.contains(reference)
                    && (window.sourceTitle.isEmpty() || window.sourceTitle == binding.sourceTitle)) {
                    binding.windowIds.insert(reference, window.id);
                }
            }
        }
    };
    migrateWindows(config.replicas, ownership, &config.logicBindings);
    for (int index = 0; index < kPresetCount; ++index) {
        auto& slot = config.presets[index];
        if (slot.logicBindings) {
            migrateWindows(slot.replicas, savedOwnership[index], &*slot.logicBindings);
        } else {
            migrateWindows(slot.replicas, ownership, nullptr);
        }
    }
}

void migrateLogicRegionReferences(AppConfig& config)
{
    const auto migrate = [&](QString& id) {
        if (id.startsWith(namedPrefix) || id.startsWith(idPrefix) || id.startsWith(missingPrefix)) { return; }
        for (const auto& window : config.replicas) {
            if (window.id != id || !window.capturedRegion.isValid()) { continue; }
            const auto reference = existingRegionReference(window, config.regionPresets);
            if (!reference.isEmpty()) { id = reference; }
            return;
        }
    };
    for (auto& rule : config.colorRules) { migrateRuleReferences(rule, migrate); }
}

void migrateLogicBindings(AppConfig& config)
{
    QHash<QString, ReplicaConfig> oldWindows;
    for (const auto& replica : config.replicas) {
        if (!replica.customRegion) { oldWindows.insert(replica.id, replica); }
    }
    const auto makeTemplate = [&](const QString& id) -> QString {
        if (!oldWindows.contains(id)) { return id; }
        const auto original = oldWindows.value(id);
        if (!original.capturedRegion.isValid() || original.capturedRegion.isEmpty()) { return id; }
        const auto existing = existingRegionReference(original, config.regionPresets);
        if (!existing.isEmpty()) { return existing; }
        QString name = QStringLiteral("迁移区域 %1").arg(config.regionPresets.size() + 1);
        QSet<QString> names;
        for (const auto& preset : config.regionPresets) { names.insert(preset.name); }
        while (names.contains(name)) { name += QStringLiteral("副本"); }
        config.regionPresets.append({name, original.capturedRegion, original.statisticsIntervalMs});
        return logicRegionPresetId(config.regionPresets.last());
    };
    for (auto& rule : config.colorRules) {
        QSet<QString> sources;
        bool legacy = false;
        for (const auto& condition : rule.windowConditions) {
            const auto window = oldWindows.constFind(condition.replicaId);
            if (window != oldWindows.cend() && !window->sourceTitle.isEmpty()) {
                sources.insert(window->sourceTitle); legacy = true;
            }
        }
        const auto target = oldWindows.constFind(rule.targetReplicaId);
        if (target != oldWindows.cend() && !target->sourceTitle.isEmpty()) { legacy = true; sources.insert(target->sourceTitle); }
        if (!legacy) { continue; }
        bool exists = false;
        for (const auto& binding : config.logicBindings) { exists = exists || binding.ruleNumber == rule.number; }
        LogicBindingConfig* created = nullptr;
        if (!exists) {
            LogicBindingConfig binding; binding.ruleNumber = rule.number;
            binding.enabled = rule.enabled && sources.size() == 1;
            if (sources.size() == 1) { binding.sourceTitle = *sources.cbegin(); }
            config.logicBindings.append(binding);
            if (sources.size() == 1) { created = &config.logicBindings.last(); }
        }
        migrateRuleReferences(rule, [&](QString& id) {
            const auto reference = makeTemplate(id);
            // The original window may already have a fine-tuned rectangle.
            if (created && reference != id && !created->windowIds.contains(reference)
                && oldWindows.value(id).sourceTitle == created->sourceTitle) {
                created->windowIds.insert(reference, id);
            }
            id = reference;
        });
    }
}
