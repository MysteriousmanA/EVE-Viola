#include "features/replica/replica_sync_plan.h"

#include <utility>
#include <QSet>

QList<WindowInfo> replicaSyncTargets(
    std::uintptr_t sourceHwnd, const QList<WindowInfo>& availableWindows)
{
    QList<WindowInfo> targets;
    QSet<std::uintptr_t> seen{sourceHwnd};
    for (const auto& window : availableWindows) {
        if (seen.contains(window.hwnd)) { continue; }
        seen.insert(window.hwnd);
        targets.append(window);
    }
    return targets;
}

ReplicaSyncPlan planReplicaSync(
    const QList<ReplicaSyncEntry>& replicas, std::uintptr_t sourceHwnd, const WindowInfo& target)
{
    if (target.hwnd == 0 || target.hwnd == sourceHwnd) { return {}; }

    ReplicaSyncPlan plan;
    for (const auto& replica : replicas) {
        if (replica.sourceHwnd == sourceHwnd) {
            auto config = replica.desiredConfig;
            config.sourceTitle = target.title;
            config.capturedRegion = replica.capturedRegion.value_or(QRect{});
            plan.replicasToCreate.append(std::move(config));
        } else if (replica.sourceHwnd == target.hwnd) {
            plan.replicasToClose.append(replica.id);
        }
    }
    if (plan.replicasToCreate.isEmpty()) { plan.replicasToClose.clear(); }
    return plan;
}
