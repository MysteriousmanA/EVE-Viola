#pragma once

#include "config/config_types.h"
#include "platform/window_info.h"

struct ReplicaRestorePlan {
    QList<ReplicaConfig> active;
    QList<ReplicaConfig> dormant;
};

[[nodiscard]] const WindowInfo* findReplicaRestoreSource(
    const QList<WindowInfo>& windows, const QString& title);
[[nodiscard]] ReplicaRestorePlan planReplicaRestore(
    const QList<ReplicaConfig>& replicas, const QList<WindowInfo>& windows, bool restoreWithGame);
