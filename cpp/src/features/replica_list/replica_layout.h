#pragma once

#include <optional>
#include <QList>
#include <QRect>

// One screen, grouped by replica type. The result preserves both input orders.
using ReplicaLayout = QList<QList<QRect>>;

struct ReplicaSizeConstraint {
    QSize minimum{1, 1};
    double aspectRatio{}; // Zero for a window without a fixed source aspect ratio.
    bool operator==(const ReplicaSizeConstraint&) const = default;
};

[[nodiscard]] std::optional<ReplicaLayout> optimizeReplicaLayout(
    const ReplicaLayout& groups, const QRect& workArea,
    const QList<QList<ReplicaSizeConstraint>>& constraints = {});

[[nodiscard]] QRect replicaGroupBounds(const QList<QRect>& group);
[[nodiscard]] std::optional<QPoint> nearestFreeOrigin(
    QSize size, QPointF preferred, const QRect& area, const QList<QRect>& occupied);
[[nodiscard]] QList<QRect> moveReplicaGroup(
    const QList<QRect>& group, QPoint delta, const QRect& area, const QList<QRect>& obstacles);
[[nodiscard]] QList<QRect> resizeReplicaGroup(
    const QList<QRect>& group, const QList<ReplicaSizeConstraint>& constraints,
    Qt::Edges edges, QPoint delta, const QRect& area, const QList<QRect>& obstacles);
