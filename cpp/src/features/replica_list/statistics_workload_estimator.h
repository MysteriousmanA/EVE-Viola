#pragma once
#include <QList>
#include <QRect>
#include <QSize>
#include <optional>
#include <cstdint>
struct StatisticsWorkloadInput {
    std::uintptr_t hwnd{};
    QSize frameSize;
    std::optional<QRect> region;
    qint64 periodMs{};
};
struct StatisticsWorkloadEstimate {
    bool samplingScheduled{};
    double capturePixelsPerSecond{};
    double scanPixelsPerSecond{};
};
StatisticsWorkloadEstimate
estimateStatisticsWorkload(const QList<StatisticsWorkloadInput> &requests);
