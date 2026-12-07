#pragma once

#include <cstdint>
#include <optional>

#include "config/config_types.h"
#include "features/replica/replica_manager.h"
#include "platform/window_info.h"

struct ReplicaSyncEntry {
    ReplicaId id;
    std::uintptr_t sourceHwnd;
    ReplicaConfig desiredConfig;
    std::optional<QRect> capturedRegion;
};

struct ReplicaSyncPlan {
    QList<ReplicaId> replicasToClose;
    QList<ReplicaConfig> replicasToCreate;
};

[[nodiscard]] QList<WindowInfo> replicaSyncTargets(
    std::uintptr_t sourceHwnd, const QList<WindowInfo>& availableWindows);

[[nodiscard]] ReplicaSyncPlan planReplicaSync(
    const QList<ReplicaSyncEntry>& replicas, std::uintptr_t sourceHwnd, const WindowInfo& target);
