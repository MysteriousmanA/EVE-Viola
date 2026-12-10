#pragma once

#include <algorithm>
#include <array>
#include <QList>
#include <QString>
#include <QStringList>

inline const QString kDefaultPreviousClientKey{QStringLiteral("PageUp")};
inline const QString kDefaultNextClientKey{QStringLiteral("PageDown")};
inline const QString kDefaultTriggerSwitchKey{QStringLiteral("KeyboardVK:20:0")};
inline constexpr int kMaxCycleGroups = 4;

struct QuickSwitchKeyboardInput {
    int virtualKey{};
    bool extended{};
};

// Older bindings could switch from any associated logic to a specific rule.
inline constexpr int kLegacyAnyLogicRule = -1;

struct LogicShortcut {
    QString key;
    int modifiers{}; // Qt keyboard modifier mask, independent of left/right keys.
    int fromRule{}; // Zero starts the target. Only legacy bindings use -1.
    int toRule{};   // Zero ends the source.
    bool requireTriggered{};

    bool operator==(const LogicShortcut&) const = default;
};

struct AccountConfig {
    QString windowTitle;
    QString nickname;

    bool operator==(const AccountConfig&) const = default;
};

[[nodiscard]] inline QString accountNickname(const QString& windowTitle,
                                             const QList<AccountConfig>& accounts)
{
    const auto account = std::ranges::find(accounts, windowTitle, &AccountConfig::windowTitle);
    return account == accounts.cend() ? QString{} : account->nickname.trimmed();
}

struct CycleGroup {
    QString name;
    QStringList members;
    bool customOrder{false};

    bool operator==(const CycleGroup&) const = default;
};

struct QuickSwitchConfig {
    QStringList previousClientKeys{QStringLiteral("PageUp")};
    QStringList nextClientKeys{QStringLiteral("PageDown")};
    QString triggerSwitchKey{kDefaultTriggerSwitchKey};
    int triggerSwitchRecentSeconds{10};
    QList<AccountConfig> accounts;
    std::array<CycleGroup, kMaxCycleGroups> cycleGroups;
    int activeCycleGroup{-1};
    QList<LogicShortcut> logicShortcuts;
};
