#pragma once

#include <QHash>
#include <QSet>

#include "config/config_types.h"
#include "platform/window_info.h"

struct LogicReplicaPlan {
    QList<ReplicaConfig> configurations;
    QList<LogicBindingConfig> bindings;
    QHash<QString, ReplicaConfig> required;
    QHash<QString, WindowInfo> selectedSources;
};

[[nodiscard]] LogicReplicaPlan planLogicReplicas(
    const QList<ReplicaConfig>& configurations, const QList<LogicBindingConfig>& bindings,
    const QList<ColorRule>& rules, const QList<ReplicaConfig>& templates,
    const QList<WindowInfo>& sources, const QMultiHash<QString, WindowInfo>& activeSources,
    QPoint initialPosition, bool createMissing);

struct LogicReplicaRestorePlan {
    QList<ReplicaConfig> dormant;
    QList<ReplicaConfig> toRestore;
};

[[nodiscard]] LogicReplicaRestorePlan planLogicReplicaRestore(
    const LogicReplicaPlan& plan, const QSet<QString>& activeIds,
    const QList<ReplicaConfig>& dormant, bool restoreWithGame, bool createMissing);
