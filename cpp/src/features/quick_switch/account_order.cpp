#include "features/quick_switch/account_order.h"

#include <algorithm>
#include <utility>
#include <QCollator>
#include <QHash>

namespace {
QCollator nameCollator()
{
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    return collator;
}
} // namespace

QString accountName(const QString& windowTitle)
{
    auto name = windowTitle.trimmed();
    const QString prefix = QStringLiteral("EVE -");
    if (name.startsWith(prefix, Qt::CaseInsensitive)) {
        name = name.mid(prefix.size()).trimmed();
    }
    return name;
}

QStringList orderedCycleMembers(const CycleGroup& group, const QList<AccountConfig>& accounts)
{
    auto titles = group.members;
    if (group.customOrder) { return titles; }

    QHash<QString, QString> names;
    for (const auto& account : accounts) {
        const auto nickname = account.nickname.trimmed();
        if (!nickname.isEmpty()) { names.insert(account.windowTitle, nickname); }
    }
    for (const auto& title : std::as_const(titles)) {
        if (!names.contains(title)) { names.insert(title, accountName(title)); }
    }
    const auto collator = nameCollator();
    std::sort(titles.begin(), titles.end(), [&](const QString& a, const QString& b) {
        const int byName = collator.compare(names.value(a), names.value(b));
        if (byName != 0) { return byName < 0; }
        const int byTitle = collator.compare(a, b);
        return byTitle != 0 ? byTitle < 0 : a < b;
    });
    return titles;
}

quintptr cycleTarget(const QList<WindowInfo>& clients, const QuickSwitchConfig& config,
                     quintptr foreground, bool next)
{
    QList<quintptr> order;
    if (config.activeCycleGroup == -1) {
        for (const auto& client : clients) { order.append(client.hwnd); }
    } else {
        if (config.activeCycleGroup < 0 || config.activeCycleGroup >= kMaxCycleGroups) { return 0; }
        const auto& group = config.cycleGroups[static_cast<std::size_t>(config.activeCycleGroup)];
        QMultiHash<QString, quintptr> online;
        for (const auto& client : clients) { online.insert(client.title, client.hwnd); }
        for (const auto& title : orderedCycleMembers(group, config.accounts)) {
            auto matches = online.values(title);
            std::sort(matches.begin(), matches.end());
            order.append(matches);
        }
    }
    const auto index = order.indexOf(foreground);
    if (index < 0 || order.size() < 2) { return 0; }
    return order.at((index + (next ? 1 : order.size() - 1)) % order.size());
}

QList<WindowInfo> clientsByAccountName(QList<WindowInfo> clients)
{
    const auto collator = nameCollator();
    std::sort(clients.begin(), clients.end(), [&](const WindowInfo& a, const WindowInfo& b) {
        const int byName = collator.compare(accountName(a.title), accountName(b.title));
        if (byName != 0) { return byName < 0; }
        if (a.title != b.title) { return a.title < b.title; }
        return a.hwnd < b.hwnd;
    });
    return clients;
}
