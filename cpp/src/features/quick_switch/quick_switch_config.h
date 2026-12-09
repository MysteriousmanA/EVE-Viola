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
};
