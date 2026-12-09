#pragma once

#include "features/replica_list/replica_layout.h"

#include <functional>

#include <QColor>
#include <QList>
#include <QRect>
#include <QStringList>

class QWidget;

struct ReplicaLayoutPreviewGroup {
    QList<QRect> windows; // Global Qt logical coordinates, in the same order as constraints and labels.
    QList<ReplicaSizeConstraint> constraints;
    QStringList labels;
    QColor color;
};

bool showReplicaLayoutPreview(
    QWidget* owner,
    const QList<ReplicaLayoutPreviewGroup>& groups,
    std::function<void(const ReplicaLayout&)> accept);
