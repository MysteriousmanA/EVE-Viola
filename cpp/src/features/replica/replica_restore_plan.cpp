#include "features/replica/replica_restore_plan.h"

const WindowInfo* findReplicaRestoreSource(const QList<WindowInfo>& windows, const QString& title)
{
    const WindowInfo* match = nullptr;
    for (const auto& window : windows) {
        if (window.title != title) {
            continue;
        }
        if (match) {
            return nullptr;
        }
        match = &window;
    }
    return match;
}

ReplicaRestorePlan planReplicaRestore(
    const QList<ReplicaConfig>& replicas, const QList<WindowInfo>& windows, bool restoreWithGame)
{
    ReplicaRestorePlan plan;
    for (const auto& replica : replicas) {
        if (restoreWithGame && !replica.sourceTitle.isEmpty()
            && !findReplicaRestoreSource(windows, replica.sourceTitle)) {
            plan.dormant.append(replica);
        } else {
            plan.active.append(replica);
        }
    }
    return plan;
}
