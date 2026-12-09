#include "platform/region_readback.h"

#include "runtime/performance_recorder.h"
#include "runtime/runtime_logger.h"

void RegionReadback::setEnabled(bool enabled)
{
    // A worker holds its own copy until it has closed its active session.
    // Release the last device reference outside the state lock.
    RegionReader retired;
    QMutexLocker lock(&mutex_);
    if (this->enabled() == enabled) { return; }
    ++generation_;
    retired.swap(reader_);
    sources_.clear();
    lastMessage_.clear();
}

std::optional<RegionFrame> RegionReadback::tryRead(
    const RegionReader& overrideReader, std::uintptr_t hwnd, const QList<std::optional<QRect>>& regions)
{
    using Clock = std::chrono::steady_clock;
    const auto generation = generation_.load();
    if (!(generation & 1u)) { return std::nullopt; }
    RegionFrame frame;
    {
        QMutexLocker lock(&mutex_);
        const auto source = sources_.constFind(hwnd);
        if (source != sources_.cend() && Clock::now() < source->retryAfter) {
            frame.error = source->error;
        }
    }
    const bool attempt = frame.error.isEmpty();
    quint64 bytes = 0;
    if (attempt) {
        const auto start = PerformanceRecorder::nowNs();
        try {
            RegionReader reader = overrideReader;
            if (!reader) {
                QMutexLocker lock(&mutex_);
                if (generation_.load() != generation) { return std::nullopt; }
                if (!reader_) { reader_ = createGraphicsCaptureReader(); }
                reader = reader_;
            }
            if (reader) { frame = reader(hwnd, regions); }
            else { frame.error = QStringLiteral("系统不支持 WGC"); }
        } catch (...) {
            frame.error = QStringLiteral("捕获异常");
        }
        if (frame.error.isEmpty()) {
            const QRect bounds(QPoint{}, frame.clientSize);
            if (bounds.isEmpty() || frame.tiles.size() != regions.size()) {
                frame.error = QStringLiteral("画面尺寸无效");
            } else {
                for (qsizetype i = 0; i < regions.size(); ++i) {
                    const auto expected = regions[i].value_or(bounds).intersected(bounds);
                    const auto& tile = frame.tiles[i];
                    if (expected.isEmpty() && tile.isNull()) { continue; }
                    if (tile.isNull() || tile.size() != expected.size()
                        || tile.format() != QImage::Format_ARGB32) {
                        frame.error = QStringLiteral("区域数据不完整");
                        break;
                    }
                    bytes += tile.sizeInBytes();
                }
            }
        }
        const auto elapsed = PerformanceRecorder::nowNs() - start;
        PerformanceRecorder::record("wgc.capture", elapsed, hwnd, bytes, !frame.error.isEmpty());
        if (frame.error.isEmpty()) {
            PerformanceRecorder::record("native.capture_total", elapsed, hwnd, bytes);
        }
    }

    const bool success = frame.error.isEmpty();
    auto message = success ? QStringLiteral("最近采样使用 WGC")
        : QStringLiteral("最近采样回退到原方式（%1）").arg(frame.error);
    if (success && !frame.borderStatus.isEmpty()) {
        message += QStringLiteral("（%1）").arg(frame.borderStatus);
    }
    bool notify = false;
    bool changed = false;
    {
        QMutexLocker lock(&mutex_);
        if (generation_.load() != generation) { return std::nullopt; }
        if (sources_.size() >= 256 && !sources_.contains(hwnd)) { sources_.clear(); }
        changed = !sources_.contains(hwnd) || sources_[hwnd].error != frame.error;
        if (attempt) {
            sources_[hwnd] = {success ? Clock::time_point{} : Clock::now() + std::chrono::seconds(30),
                              frame.error};
        }
        notify = lastMessage_ != message;
        lastMessage_ = message;
    }
    if (changed) {
        RuntimeLogger::writeEvent(QStringLiteral("statistics_capture_backend"), {
            {QStringLiteral("source_hwnd"), RuntimeLogger::formatWindowHandle(hwnd)},
            {QStringLiteral("backend"), success ? QStringLiteral("wgc") : QStringLiteral("original")},
            {QStringLiteral("reason"), frame.error},
        });
    }
    if (notify) { emit statusChanged(generation, message); }
    if (!success) {
        PerformanceRecorder::record("wgc.fallback", 0, hwnd);
        return std::nullopt;
    }
    return frame;
}
