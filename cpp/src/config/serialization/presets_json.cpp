#include "config/serialization/presets_json.h"
#include "config/serialization/replicas_json.h"
#include "config/serialization/color_rules_json.h"

namespace ConfigSerialization
{
QJsonObject presetToJson(const PresetConfig& preset)
{
    QJsonArray replicas;
    for (const auto& replica : preset.replicas) {
        replicas.append(replicaToJson(replica));
    }
    QJsonObject result{
        {QStringLiteral("name"), preset.name},
        {QStringLiteral("hasConfig"), preset.hasConfig},
        {QStringLiteral("replicas"), replicas},
    };
    if (preset.logicBindings) {
        result.insert(QStringLiteral("logicBindings"),
            colorRulesSectionToJson({}, 1, *preset.logicBindings).value(QStringLiteral("logicBindings")));
    }
    return result;
}

PresetConfig parsePresetObject(const QJsonObject& object)
{
    PresetConfig preset;
    preset.name = object.value(QStringLiteral("name")).toString();
    preset.hasConfig = object.value(QStringLiteral("hasConfig")).toBool(false);
    preset.replicas = parseReplicas(object.value(QStringLiteral("replicas")).toArray());
    if (object.value(QStringLiteral("logicBindings")).isArray()) {
        preset.logicBindings = parseLogicBindings(object.value(QStringLiteral("logicBindings")).toArray());
    }
    return preset;
}
} // namespace ConfigSerialization
