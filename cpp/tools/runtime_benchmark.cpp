#include "features/replica/statistics_coordinator.h"

#include <algorithm>
#include <random>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTextStream>
#include <QTimer>

namespace {

// Keep timing outside CTest. Machine load affects these numbers.
template<class Work>
double medianMs(Work work)
{
    work();
    QList<qint64> samples;
    for (int i = 0; i < 21; ++i) {
        QElapsedTimer timer;
        timer.start();
        work();
        samples.append(timer.nsecsElapsed());
    }
    std::sort(samples.begin(), samples.end());
    return samples.at(samples.size() / 2) / 1e6;
}

auto capture(std::uintptr_t, const QList<std::optional<QRect>>& regions)
{
    return QList<std::optional<PixelStatistics>>(regions.size(), PixelStatistics{});
}

void measureWork(QTextStream& out)
{
    QImage frame(1920, 1080, QImage::Format_RGB32);
    std::mt19937 random(42);
    for (int y = 0; y < frame.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(frame.scanLine(y));
        for (int x = 0; x < frame.width(); ++x) {
            row[x] = 0xff000000u | (random() & 0xffffffu);
        }
    }
    const QList<PixelColorTarget> custom{{QStringLiteral("#304f5b"), 20},
                                        {QStringLiteral("#ff2200"), 32}};
    for (const auto& targets : {defaultPixelColorTargets(), custom}) {
        const auto plan = compilePixelStatisticsPlan(targets);
        PixelStatistics result;
        const double ms = medianMs([&] {
            result = calculatePlannedPixelStatistics(frame.constBits(), frame.width(),
                frame.height(), frame.bytesPerLine(), std::nullopt, plan);
        });
        out << "1080p scan (" << plan.matchers.size() << " custom), median_ms=" << ms
            << " rgb_counts=" << result.redCount << ',' << result.whiteCount << ',' << result.blueCount;
        for (const auto& match : result.colors) { out << ',' << match.count; }
        out << '\n';
    }

    const double ms = medianMs([] {
        StatisticsCoordinator coordinator([] { return qint64{0}; }, StatisticsCapture{capture},
            [](auto task) { task(); });
        for (int i = 0; i < 300; ++i) {
            coordinator.upsert(i + 1, 1 + i % 30, QRect(i, 0, 10, 10), 3000);
        }
        coordinator.processDue(); // Include planning through the first dispatch.
        QCoreApplication::sendPostedEvents(&coordinator, QEvent::MetaCall);
    });
    out << "300 registrations / 30 sources, median_ms=" << ms << Qt::endl;
}

bool measureTimers(QTextStream& out, int sources, int periodMs)
{
    QEventLoop loop;
    QElapsedTimer clock;
    clock.start();
    StatisticsCoordinator coordinator([&] { return clock.elapsed(); }, StatisticsCapture{capture},
        [](auto task) { task(); });
    int wakes = 0;
    auto* timer = coordinator.findChild<QTimer*>();
    if (!timer) { return false; }
    QObject::connect(timer, &QTimer::timeout, &loop, [&] { ++wakes; });
    QList<qint64> delays;
    QList<int> counts(sources, 0);
    const auto origin = clock.elapsed();
    QObject::connect(&coordinator, &StatisticsCoordinator::statisticsReady, &loop,
        [&](ReplicaId id, qint64, qint64) {
            const auto index = static_cast<int>(id) - 1;
            const auto due = origin + periodMs * index / sources + periodMs * counts[index]++;
            delays.append(clock.elapsed() - due);
            if (delays.size() == sources * 2) { loop.quit(); }
        });
    for (int i = 1; i <= sources; ++i) { coordinator.upsert(i, i, std::nullopt, periodMs); }
    QTimer::singleShot(3 * periodMs, &loop, &QEventLoop::quit);
    loop.exec();
    if (!std::all_of(counts.cbegin(), counts.cend(), [](int n) { return n == 2; })) { return false; }
    std::sort(delays.begin(), delays.end());
    out << sources << " sources, period_ms=" << periodMs << " deliveries=" << delays.size()
        << " timer_timeouts=" << wakes << " delay_p95_ms=" << delays.at((95 * delays.size() - 1) / 100)
        << " delay_max_ms=" << delays.last() << Qt::endl;
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    measureWork(out);
    return measureTimers(out, 1, 6000) && measureTimers(out, 10, 3000) ? 0 : 1;
}
