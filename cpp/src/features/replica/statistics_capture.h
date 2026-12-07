#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include <QList>
#include <QRect>
#include <QSize>

#include "features/replica/pixel_statistics_calculator.h"

struct PixelStatisticsRequest {
    std::optional<QRect> region;
    QList<PixelColorTarget> targets;
};

struct StatisticsCaptureBatch {
    // One result per request, in request order. An empty entry means the
    // corresponding region is unavailable.
    QList<std::optional<PixelStatistics>> results;
    QSize frameSize;
};

// The scheduler invokes this on its capture workers. Implementations may throw
// to report that the entire batch failed.
using PlannedStatisticsCapture = std::function<StatisticsCaptureBatch(
    std::uintptr_t, const QList<PixelStatisticsRequest>&)>;
