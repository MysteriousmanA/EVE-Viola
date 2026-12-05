#pragma once

#include "config/config_types.h"

inline QString logicAccountKey(const QString& title, const QString& processName)
{
    return processName.toCaseFolded() + QChar(0) + title;
}

using LogicBindingKey = QPair<int, QString>;

inline LogicBindingKey logicBindingKey(const LogicBindingConfig& binding)
{
    return {binding.ruleNumber, logicAccountKey(binding.sourceTitle, binding.sourceProcessName)};
}

// Keep the first enabled binding, falling back to the first disabled one.
inline QHash<LogicBindingKey, int> logicBindingOwners(const QList<LogicBindingConfig>& bindings)
{
    QHash<LogicBindingKey, int> owners;
    for (int i = 0; i < bindings.size(); ++i) {
        const auto& binding = bindings[i];
        if (binding.sourceTitle.isEmpty()) { continue; }
        const auto key = logicBindingKey(binding);
        const int previous = owners.value(key, -1);
        if (previous < 0 || (!bindings[previous].enabled && binding.enabled)) {
            owners.insert(key, i);
        }
    }
    return owners;
}

inline void normalizeLogicBindings(AppConfig& config)
{
    const auto owners = logicBindingOwners(config.logicBindings);
    QSet<QString> presetIds;
    for (const auto& preset : config.presets) {
        if (!preset.logicBindings) { continue; }
        for (const auto& binding : *preset.logicBindings) { presetIds.insert(binding.id); }
    }
    for (int i = config.logicBindings.size() - 1; i >= 0; --i) {
        auto& binding = config.logicBindings[i];
        if (binding.sourceTitle.isEmpty() || owners.value(logicBindingKey(binding)) == i) { continue; }
        if (!presetIds.contains(binding.id)) {
            config.logicBindings.removeAt(i);
            continue;
        }
        // Presets restore assignments by ID. Keep the row available for other presets.
        binding.enabled = false;
        binding.sourceTitle.clear();
        binding.windowIds.clear();
    }
}
