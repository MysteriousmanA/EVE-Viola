#include "config/serialization/application_options_json.h"

#include <QJsonArray>

#include "config/config_validation.h"
namespace ConfigSerialization
{
void parseApplicationOptions(const QJsonObject& object, AppConfig& config)
{
    config.theme = object.value(QStringLiteral("theme")).toString() == QStringLiteral("white")
        ? AppTheme::White : AppTheme::Black;
    config.defaultPresetSlot =
        qBound(0, object.value(QStringLiteral("defaultPresetSlot")).toInt(0), kPresetCount);
    config.restoreWindowsWithGame =
        object.value(QStringLiteral("restoreWindowsWithGame")).toBool(false);
    config.keepInTray = object.value(QStringLiteral("keepInTray")).toBool(false);
    config.useGraphicsCapture = object.value(QStringLiteral("useGraphicsCapture"))
        .toBool(AppConfig::kDefaultUseGraphicsCapture);
    config.raiseReplicaOnClick = object.value(QStringLiteral("raiseReplicaOnClick")).toBool(true);
    config.lockReplicaSize = object.value(QStringLiteral("lockReplicaSize")).toBool(false);
    config.lockedReplicaSizeIds.clear();
    if (config.lockReplicaSize) {
        for (const auto& value : object.value(QStringLiteral("lockedReplicaSizeIds")).toArray()) {
            const auto id = value.toString();
            if (!id.isEmpty()) {
                config.lockedReplicaSizeIds.insert(id);
            }
        }
    }
    config.activateSourceOnColorLogicTrigger =
        object.value(QStringLiteral("activateSourceOnColorLogicTrigger")).toBool(true);
    config.automaticActivationCooldownMs =
        object.value(QStringLiteral("automaticActivationCooldownMs"))
            .toInt(kDefaultAutomaticActivationCooldownMs);
    if (!isValidAutomaticActivationCooldownMs(config.automaticActivationCooldownMs)) {
        config.automaticActivationCooldownMs = kDefaultAutomaticActivationCooldownMs;
    }
    config.automaticActivationMouseQuietPeriodMs =
        object.value(QStringLiteral("automaticActivationMouseQuietPeriodMs"))
            .toInt(kDefaultAutomaticActivationMouseQuietPeriodMs);
    if (!isValidAutomaticActivationMouseQuietPeriodMs(
            config.automaticActivationMouseQuietPeriodMs)) {
        config.automaticActivationMouseQuietPeriodMs =
            kDefaultAutomaticActivationMouseQuietPeriodMs;
    }
}
QJsonObject applicationOptionsToJson(const AppConfig& config)
{
    QStringList lockedIds = config.lockedReplicaSizeIds.values();
    lockedIds.sort();
    return {
        {QStringLiteral("theme"), config.theme == AppTheme::White ? QStringLiteral("white") : QStringLiteral("black")},
        {QStringLiteral("defaultPresetSlot"), config.defaultPresetSlot},
        {QStringLiteral("restoreWindowsWithGame"), config.restoreWindowsWithGame},
        {QStringLiteral("keepInTray"), config.keepInTray},
        {QStringLiteral("useGraphicsCapture"), config.useGraphicsCapture},
        {QStringLiteral("raiseReplicaOnClick"), config.raiseReplicaOnClick},
        {QStringLiteral("lockReplicaSize"), config.lockReplicaSize},
        {QStringLiteral("lockedReplicaSizeIds"), QJsonArray::fromStringList(lockedIds)},
        {QStringLiteral("activateSourceOnColorLogicTrigger"),
         config.activateSourceOnColorLogicTrigger},
        {QStringLiteral("automaticActivationCooldownMs"),
         isValidAutomaticActivationCooldownMs(config.automaticActivationCooldownMs)
             ? config.automaticActivationCooldownMs
             : kDefaultAutomaticActivationCooldownMs},
        {QStringLiteral("automaticActivationMouseQuietPeriodMs"),
         isValidAutomaticActivationMouseQuietPeriodMs(config.automaticActivationMouseQuietPeriodMs)
             ? config.automaticActivationMouseQuietPeriodMs
             : kDefaultAutomaticActivationMouseQuietPeriodMs},
    };
}
} // namespace ConfigSerialization
