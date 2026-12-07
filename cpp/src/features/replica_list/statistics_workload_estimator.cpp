#include "features/replica_list/statistics_workload_estimator.h"
#include <algorithm>
#include <limits>
#include <numeric>
#include <utility>
#include <QMap>
namespace {

// Registrations for one source share a phase. Count the union of their
// periodic requests so coincident captures/scans contribute only once.
double estimatedStatisticsRequestsPerSecond(const QList<qint64> &periods)
{
    QMap<qint64, qint64> periodCoefficients;
    for (const qint64 interval : periods) {
        auto nextCoefficients = periodCoefficients;
        ++nextCoefficients[interval];
        for (auto period = periodCoefficients.cbegin(); period != periodCoefficients.cend();
             ++period) {
            const qint64 factor = period.key() / std::gcd(period.key(), interval);
            if (factor <= std::numeric_limits<qint64>::max() / interval) {
                nextCoefficients[factor * interval] -= period.value();
            }
        }
        for (auto period = nextCoefficients.begin(); period != nextCoefficients.end();) {
            if (period.value() == 0) {
                period = nextCoefficients.erase(period);
            } else {
                ++period;
            }
        }
        periodCoefficients = std::move(nextCoefficients);
    }

    double requestsPerSecond = 0.0;
    for (auto period = periodCoefficients.cbegin(); period != periodCoefficients.cend(); ++period) {
        requestsPerSecond += static_cast<double>(period.value()) * 1000.0 / period.key();
    }
    return requestsPerSecond;
}

} // namespace

StatisticsWorkloadEstimate
estimateStatisticsWorkload(const QList<StatisticsWorkloadInput> &requests)
{
    struct RegionRequests {
        std::optional<QRect> region;
        QList<qint64> periods;
    };
    struct SourceRequests {
        std::uintptr_t hwnd{};
        QSize frameSize;
        QList<qint64> periods;
        QList<RegionRequests> regions;
    };

    QList<SourceRequests> sources;
    for (const auto &request : requests) {
        if (request.periodMs <= 0 || request.hwnd == 0) {
            continue;
        }
        const auto hwnd = request.hwnd;
        auto source =
            std::find_if(sources.begin(), sources.end(), [hwnd](const SourceRequests &candidate) {
                return candidate.hwnd == hwnd;
            });
        if (source == sources.end()) {
            sources.append(SourceRequests{hwnd, request.frameSize, {}, {}});
            source = sources.end() - 1;
        } else if (!source->frameSize.isValid() || source->frameSize.isEmpty()) {
            source->frameSize = request.frameSize;
        }
        const qint64 period = request.periodMs;
        if (!source->periods.contains(period)) {
            source->periods.append(period);
        }

        const auto &capturedRegion = request.region;
        auto region = std::find_if(source->regions.begin(), source->regions.end(),
                                   [&capturedRegion](const RegionRequests &candidate) {
                                       return candidate.region == capturedRegion;
                                   });
        if (region == source->regions.end()) {
            source->regions.append(RegionRequests{capturedRegion, {period}});
        } else if (!region->periods.contains(period)) {
            region->periods.append(period);
        }
    }

    StatisticsWorkloadEstimate estimate;
    estimate.samplingScheduled = !sources.isEmpty();
    bool unknownFrameSize = false;
    for (const auto &source : std::as_const(sources)) {
        if (source.frameSize.isEmpty()) {
            unknownFrameSize = true;
            continue;
        }
        const QRect sourceBounds(QPoint(0, 0), source.frameSize);
        const double framePixels =
            static_cast<double>(source.frameSize.width()) * source.frameSize.height();
        // One full client frame is captured for all regions due on the same beat.
        estimate.capturePixelsPerSecond +=
            framePixels * estimatedStatisticsRequestsPerSecond(source.periods);

        for (const auto &request : source.regions) {
            const QRect region = request.region
                ? request.region->normalized().intersected(sourceBounds)
                : sourceBounds;
            if (!region.isEmpty()) {
                const double regionPixels = static_cast<double>(region.width()) * region.height();
                estimate.scanPixelsPerSecond +=
                    regionPixels * estimatedStatisticsRequestsPerSecond(request.periods);
            }
        }
    }
    // Missing dimensions must not be presented as zero workload.
    if (unknownFrameSize) {
        estimate.capturePixelsPerSecond = -1.0;
        estimate.scanPixelsPerSecond = -1.0;
    }
    return estimate;
}
