#include "features/color_rule/color_logic_window_index.h"

#include <QSet>

#include "config/config_types.h"

QHash<QString, QString> boundPresetNamesByWindow(
    const QList<LogicBindingConfig>& bindings, const QHash<QString, QString>& presetNames)
{
    QHash<QString, QString> names;
    for (const auto& binding : bindings) {
        for (auto entry = binding.windowIds.cbegin(); entry != binding.windowIds.cend(); ++entry) {
            if (!names.contains(entry.value())) {
                names.insert(entry.value(), presetNames.value(entry.key()));
            }
        }
    }
    return names;
}

QHash<QString, QList<ColorLogicRuleReference>> colorLogicReferencesByWindow(const QList<ColorRule>& rules)
{
    QHash<QString, QList<ColorLogicRuleReference>> references;
    for (const auto& rule : rules) {
        QSet<QString> windows{rule.targetReplicaId};
        for (const auto& condition : rule.windowConditions) {
            windows.insert(condition.replicaId);
        }
        for (const auto& setting : rule.windowSwitches) {
            windows.insert(setting.replicaId);
        }
        for (const auto& id : windows) {
            references[id].append({rule.number, rule.note});
        }
    }
    return references;
}
