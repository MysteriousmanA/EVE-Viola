#include "config/serialization/quick_switch_json.h"
#include <QJsonArray>
#include <QSet>
#include "features/quick_switch/quick_switch_keys.h"

namespace ConfigSerialization
{
namespace
{
QStringList parseQuickSwitchKeys(const QJsonArray& values)
{
    QStringList keys;
    for (const auto& value : values) {
        if (!value.isString()) {
            continue;
        }
        const QString key = normalizeQuickSwitchKey(value.toString());
        if (!key.isEmpty() && !keys.contains(key)) {
            keys.append(key);
        }
    }
    return keys;
}

QString normalizedTriggerKey(const QString& key)
{
    const QString normalized = normalizeQuickSwitchKey(key);
    return quickSwitchKeyboardInput(normalized) ? normalized : kDefaultTriggerSwitchKey;
}

QList<AccountConfig> normalizedAccounts(const QList<AccountConfig>& accounts)
{
    QList<AccountConfig> result;
    QSet<QString> seen;
    for (const auto& account : accounts) {
        const QString title = account.windowTitle.trimmed();
        if (!title.isEmpty() && !seen.contains(title)) {
            seen.insert(title);
            result.append(AccountConfig{title, account.nickname.trimmed()});
        }
    }
    return result;
}

QStringList normalizedMembers(QStringList members)
{
    for (QString& title : members) {
        title = title.trimmed();
    }
    members.removeAll(QString{});
    members.removeDuplicates();
    return members;
}

int validGroupIndex(int index)
{
    return index >= 0 && index < kMaxCycleGroups ? index : -1;
}
} // namespace

void parseQuickSwitchConfig(const QJsonObject& object, QuickSwitchConfig& config)
{
    const QJsonValue previousClientKeysValue = object.value(QStringLiteral("previousClientKeys"));
    const QJsonValue nextClientKeysValue = object.value(QStringLiteral("nextClientKeys"));
    if (previousClientKeysValue.isArray() && nextClientKeysValue.isArray()) {
        config.previousClientKeys = parseQuickSwitchKeys(previousClientKeysValue.toArray());
        config.nextClientKeys = parseQuickSwitchKeys(nextClientKeysValue.toArray());
        config.nextClientKeys =
            normalizeQuickSwitchKeys(config.nextClientKeys, config.previousClientKeys);
    } else {
        const QString previousClientKey =
            object.value(QStringLiteral("previousClientKey")).toString();
        const QString nextClientKey = object.value(QStringLiteral("nextClientKey")).toString();
        if (isValidQuickSwitchKey(previousClientKey) && isValidQuickSwitchKey(nextClientKey) &&
            previousClientKey != nextClientKey) {
            config.previousClientKeys = {previousClientKey};
            config.nextClientKeys = {nextClientKey};
        }
    }
    const auto migrated = [&object](const QString& key, const QString& legacyKey) {
        return object.value(object.contains(key) ? key : legacyKey);
    };
    config.triggerSwitchKey = normalizedTriggerKey(
        migrated(QStringLiteral("triggerSwitchKey"), QStringLiteral("radialSwitchKey")).toString());
    config.triggerSwitchRecentSeconds = qBound(1,
        migrated(QStringLiteral("triggerSwitchRecentSeconds"),
                 QStringLiteral("radialSwitchRecentSeconds")).toInt(10), 3600);

    QList<LogicShortcut> shortcuts;
    const auto savedShortcuts = object.value(QStringLiteral("logicShortcuts")).toArray();
    for (const auto& value : savedShortcuts) {
        const auto shortcut = value.toObject();
        const auto from = shortcut.value(QStringLiteral("fromRule"));
        const auto to = shortcut.value(QStringLiteral("toRule"));
        const bool legacy = from.isUndefined() && to.isUndefined();
        // Zero and the legacy source both have meaning. Keep malformed fields
        // outside the valid range so normalization rejects incomplete bindings.
        constexpr int invalidRule = kLegacyAnyLogicRule - 1;
        shortcuts.append({shortcut.value(QStringLiteral("key")).toString(),
                          shortcut.value(QStringLiteral("modifiers")).toInt(-1),
                          legacy ? kLegacyAnyLogicRule : from.toInt(invalidRule),
                          legacy ? shortcut.value(QStringLiteral("ruleNumber")).toInt(invalidRule)
                                 : to.toInt(invalidRule),
                          shortcut.value(QStringLiteral("requireTriggered")).toBool()});
    }
    config.logicShortcuts = normalizeLogicShortcuts(shortcuts);

    QList<AccountConfig> accounts;
    const auto savedAccounts =
        migrated(QStringLiteral("accounts"), QStringLiteral("radialAccounts")).toArray();
    for (const auto& value : savedAccounts) {
        const auto account = value.toObject();
        accounts.append(AccountConfig{account.value(QStringLiteral("windowTitle")).toString(),
                                      account.value(QStringLiteral("nickname")).toString()});
    }
    config.accounts = normalizedAccounts(accounts);

    const auto groups = object.value(QStringLiteral("cycleGroups")).toArray();
    config.cycleGroups = {};
    for (int index = 0; index < kMaxCycleGroups && index < groups.size(); ++index) {
        const auto group = groups.at(index).toObject();
        QStringList members;
        const auto savedMembers = group.value(QStringLiteral("members")).toArray();
        for (const auto& member : savedMembers) {
            members.append(member.toString());
        }
        config.cycleGroups[index] = {
            group.value(QStringLiteral("name")).toString().trimmed(),
            normalizedMembers(members),
            group.value(QStringLiteral("customOrder")).toBool(),
        };
    }
    config.activeCycleGroup =
        validGroupIndex(object.value(QStringLiteral("activeCycleGroup")).toInt(-1));
}

QJsonObject quickSwitchConfigToJson(const QuickSwitchConfig& config)
{
    const QStringList previousClientKeys = normalizeQuickSwitchKeys(config.previousClientKeys);
    const QStringList nextClientKeys =
        normalizeQuickSwitchKeys(config.nextClientKeys, previousClientKeys);
    QJsonArray shortcuts;
    for (const auto& shortcut : normalizeLogicShortcuts(config.logicShortcuts)) {
        shortcuts.append(QJsonObject{
            {QStringLiteral("key"), shortcut.key},
            {QStringLiteral("modifiers"), shortcut.modifiers},
            {QStringLiteral("fromRule"), shortcut.fromRule},
            {QStringLiteral("toRule"), shortcut.toRule},
            {QStringLiteral("requireTriggered"), shortcut.requireTriggered},
        });
    }
    QJsonArray accounts;
    for (const auto& account : normalizedAccounts(config.accounts)) {
        accounts.append(QJsonObject{
            {QStringLiteral("windowTitle"), account.windowTitle},
            {QStringLiteral("nickname"), account.nickname},
        });
    }
    QJsonArray groups;
    for (const auto& group : config.cycleGroups) {
        groups.append(QJsonObject{
            {QStringLiteral("name"), group.name.trimmed()},
            {QStringLiteral("members"), QJsonArray::fromStringList(normalizedMembers(group.members))},
            {QStringLiteral("customOrder"), group.customOrder},
        });
    }
    return {
        {QStringLiteral("previousClientKeys"), QJsonArray::fromStringList(previousClientKeys)},
        {QStringLiteral("nextClientKeys"), QJsonArray::fromStringList(nextClientKeys)},
        {QStringLiteral("triggerSwitchKey"), normalizedTriggerKey(config.triggerSwitchKey)},
        {QStringLiteral("triggerSwitchRecentSeconds"), qBound(1, config.triggerSwitchRecentSeconds, 3600)},
        {QStringLiteral("logicShortcuts"), shortcuts},
        {QStringLiteral("accounts"), accounts},
        {QStringLiteral("cycleGroups"), groups},
        {QStringLiteral("activeCycleGroup"), validGroupIndex(config.activeCycleGroup)},
    };
}
} // namespace ConfigSerialization
