#pragma once

#include <QList>
#include <QString>
#include <QStringList>

inline const QString kDefaultPreviousClientKey{QStringLiteral("PageUp")};
inline const QString kDefaultNextClientKey{QStringLiteral("PageDown")};
inline const QString kDefaultRadialSwitchKey{QStringLiteral("KeyboardVK:20:0")};

struct QuickSwitchKeyboardInput {
    int virtualKey{};
    bool extended{};
};

struct RadialAccountConfig {
    QString windowTitle;
    QString nickname;
    int position{1};

    bool operator==(const RadialAccountConfig&) const = default;
};

struct QuickSwitchConfig {
    QStringList previousClientKeys{QStringLiteral("PageUp")};
    QStringList nextClientKeys{QStringLiteral("PageDown")};
    QString radialSwitchKey{kDefaultRadialSwitchKey};
    int radialSwitchRecentSeconds{10};
    QList<RadialAccountConfig> radialAccounts;
};
