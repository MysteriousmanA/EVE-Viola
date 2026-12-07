#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include <QList>
#include <QRect>

#include "config/config_types.h"
#include "features/replica/pixel_statistics.h"

struct ReplicaSamplingRequest {
    std::uintptr_t source;
    std::optional<QRect> region;
    int intervalMs;
    QList<PixelColorTarget> targets;
};

[[nodiscard]] std::optional<ReplicaSamplingRequest> planReplicaSampling(
    std::optional<std::uintptr_t> source, const std::optional<QRect>& region, int intervalMs,
    bool managedBySharedRules, const QList<PixelColorTarget>& displayColors,
    const QList<PixelColorTarget>& sharedRuleColors, const QList<ColorRule>& localRules,
    const std::array<int, 2>& localSlots);
