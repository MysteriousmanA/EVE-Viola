#include "features/quick_switch/radial_switch_candidates.h"

void RadialSwitchCandidates::recordVisit(quintptr hwnd, qint64 now)
{
    lastVisited_.insert(hwnd, now);
}

void RadialSwitchCandidates::forgetUnavailable(const QSet<quintptr>& available)
{
    for (auto it = lastVisited_.begin(); it != lastVisited_.end();) {
        if (!available.contains(it.key())) { it = lastVisited_.erase(it); }
        else { ++it; }
    }
}

bool RadialSwitchCandidates::isEligible(
    quintptr hwnd, quintptr foregroundHwnd, int recentSeconds, qint64 now) const
{
    if (hwnd == foregroundHwnd) { return false; }
    const auto labels = triggerLabels_.constFind(hwnd);
    if (labels == triggerLabels_.cend() || labels->isEmpty()) { return false; }
    const auto visit = lastVisited_.constFind(hwnd);
    return visit == lastVisited_.cend() || now - visit.value() >= qBound(1, recentSeconds, 3600) * 1000LL;
}

QList<WindowInfo> RadialSwitchCandidates::select(const QList<WindowInfo>& clients,
    quintptr foregroundHwnd, int recentSeconds, qint64 now) const
{
    QList<WindowInfo> candidates;
    for (const auto& client : clients) {
        if (isEligible(static_cast<quintptr>(client.hwnd), foregroundHwnd, recentSeconds, now)) {
            candidates.append(client);
        }
    }
    return candidates;
}
