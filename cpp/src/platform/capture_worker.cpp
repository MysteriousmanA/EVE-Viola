#include "platform/capture_worker.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QDeadlineTimer>
#include <QProcess>
#include <QScopeGuard>
#include <QThreadStorage>
#include <qt_windows.h>

namespace {
// The frame-arrival timeout inside WGC cannot bound session setup, GPU reads,
// session teardown or PrintWindow. Never leave a scheduler slot waiting on these.
constexpr int captureTimeoutMs = 1500;
constexpr quint32 maxPacket = 512u * 1024 * 1024;
using Regions = QList<std::optional<QRect>>;

// A single job accounts for restarted children as well as live ones. The OS
// closes the last handle on force quit, even if a child is blocked in a driver.
struct CaptureJob {
    HANDLE handle = CreateJobObjectW(nullptr, nullptr);
    CaptureJob()
    {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (handle && !SetInformationJobObject(handle, JobObjectExtendedLimitInformation,
                                               &limits, sizeof(limits))) {
            CloseHandle(handle);
            handle = nullptr;
        }
    }
    ~CaptureJob() { if (handle) { CloseHandle(handle); } }
};

HANDLE captureJob()
{
    static const CaptureJob job;
    return job.handle;
}

RegionFrame originalFrame(std::uintptr_t hwnd, const Regions& regions, EveCaptureMetrics* metrics)
{
    EveCaptureFrame frame{};
    const auto release = qScopeGuard([&] { eve_viola_release_frame(&frame); });
    const auto status = eve_viola_capture_frame(hwnd, &frame, metrics);
    if (status || !frame.pixels) {
        return {{}, {}, QStringLiteral("原方式截图失败（%1）").arg(status)};
    }
    const QImage view(frame.pixels, frame.width, frame.height, frame.bytes_per_line,
                      QImage::Format_ARGB32);
    RegionFrame result;
    result.clientSize = view.size();
    for (const auto& region : regions) {
        const auto area = region.value_or(view.rect()).intersected(view.rect());
        result.tiles.append(area.isEmpty() ? QImage{} : view.copy(area));
    }
    return result;
}

bool transfer(HANDLE pipe, char* data, DWORD size, bool write)
{
    while (size) {
        DWORD done = 0;
        const bool ok = write ? WriteFile(pipe, data, size, &done, nullptr)
                              : ReadFile(pipe, data, size, &done, nullptr);
        if (!ok || !done) { return false; }
        data += done;
        size -= done;
    }
    return true;
}

class Worker {
public:
    ~Worker()
    {
        process.closeWriteChannel();
        if (process.state() != QProcess::NotRunning && !process.waitForFinished(250)) { reset(); }
    }

    RegionFrame capture(const QByteArray& request, const Regions& regions, EveCaptureMetrics* metrics)
    {
        // Discard the entire pipe on an incomplete reply, including any late pixels.
        auto discard = qScopeGuard([this] { reset(); });
        const RegionFrame failed{{}, {}, QStringLiteral("截图进程超时或中断")};
        QDeadlineTimer deadline(captureTimeoutMs, Qt::PreciseTimer);
        if (process.state() == QProcess::NotRunning && !start(deadline)) {
            return {{}, {}, QStringLiteral("无法启动截图进程")};
        }
        const quint32 size = quint32(request.size());
        if (process.write(reinterpret_cast<const char*>(&size), sizeof(size)) != sizeof(size)
            || process.write(request) != size) { return failed; }
        // waitForReadyRead also drains pending writes on the process pipe.
        quint32 length = 0;
        if (!read(reinterpret_cast<char*>(&length), sizeof(length), deadline)
            || !length || length > maxPacket) { return failed; }
        QByteArray reply(length, Qt::Uninitialized);
        if (!read(reply.data(), length, deadline)) { return failed; }
        QDataStream in(reply);
        RegionFrame frame;
        in >> frame.error >> frame.borderStatus >> frame.clientSize;
        if (metrics) { in.readRawData(reinterpret_cast<char*>(metrics), sizeof(*metrics)); }
        if (in.status() != QDataStream::Ok || !in.atEnd()) { return failed; }
        if (!frame.error.isEmpty()) {
            discard.dismiss();
            return frame;
        }
        const QRect bounds(QPoint{}, frame.clientSize);
        if (bounds.isEmpty()) { return failed; }
        // Read directly into the images used by the scanner, including full frames.
        for (const auto& region : regions) {
            const auto area = region.value_or(bounds).intersected(bounds);
            if (area.isEmpty()) { frame.tiles.append(QImage{}); continue; }
            QImage tile(area.size(), QImage::Format_ARGB32);
            if (tile.isNull() || !read(reinterpret_cast<char*>(tile.bits()), tile.sizeInBytes(), deadline)) {
                return failed;
            }
            frame.tiles.append(std::move(tile));
        }
        discard.dismiss();
        return frame;
    }

    void reset()
    {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(1000);
        }
        process.close();
    }

private:
    bool start(QDeadlineTimer deadline)
    {
        const auto job = captureJob();
        if (!job) { return false; }
        process.setStandardErrorFile(QProcess::nullDevice());
        process.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--capture-worker")});
        if (!process.waitForStarted(int(deadline.remainingTime()))) { return false; }
        const auto child = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(process.processId()));
        if (!child) { return false; }
        const auto close = qScopeGuard([&] { CloseHandle(child); });
        return AssignProcessToJobObject(job, child);
    }

    bool read(char* data, qint64 size, QDeadlineTimer deadline)
    {
        while (size > 0 && !deadline.hasExpired()) {
            if (!process.bytesAvailable() && !process.waitForReadyRead(int(deadline.remainingTime()))) {
                return false;
            }
            const auto count = process.read(data, size);
            if (count <= 0) { return false; }
            data += count;
            size -= count;
        }
        return size == 0;
    }

    QProcess process;
};
} // namespace

quint64 captureWorkerCpuNs()
{
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION times{};
    const auto job = captureJob();
    if (!job || !QueryInformationJobObject(job, JobObjectBasicAccountingInformation,
                                           &times, sizeof(times), nullptr)) { return 0; }
    return quint64(times.TotalKernelTime.QuadPart + times.TotalUserTime.QuadPart) * 100;
}

int runCaptureWorker(RegionReader graphics)
{
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const auto input = GetStdHandle(STD_INPUT_HANDLE);
    const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
    quint32 length{};
    while (transfer(input, reinterpret_cast<char*>(&length), sizeof(length), false)) {
        if (!length || length > maxPacket) { return 1; }
        QByteArray request(length, Qt::Uninitialized);
        if (!transfer(input, request.data(), length, false)) { return 1; }
        QDataStream in(request);
        bool wgc{}, profile{};
        quint64 hwnd{};
        in >> wgc >> profile >> hwnd;
        Regions regions;
        while (!in.atEnd()) {
            bool full{};
            QRect rect;
            in >> full >> rect;
            if (in.status() != QDataStream::Ok) { return 1; }
            regions.append(full ? std::nullopt : std::optional{rect});
        }
        if (regions.isEmpty()) { return 1; }
        EveCaptureMetrics metrics{};
        RegionFrame frame;
        try {
            if (wgc) {
                if (!graphics) { graphics = createGraphicsCaptureReader(); }
                frame = graphics(hwnd, regions);
            } else {
                frame = originalFrame(hwnd, regions, profile ? &metrics : nullptr);
            }
        } catch (...) {
            frame.error = QStringLiteral("截图异常");
        }
        QByteArray reply;
        QDataStream out(&reply, QIODevice::WriteOnly);
        out << frame.error << frame.borderStatus << frame.clientSize;
        if (profile) { out.writeRawData(reinterpret_cast<const char*>(&metrics), sizeof(metrics)); }
        const QRect bounds(QPoint{}, frame.clientSize);
        if (frame.error.isEmpty()) {
            if (bounds.isEmpty() || frame.tiles.size() != regions.size()) { return 1; }
            for (qsizetype i = 0; i < regions.size(); ++i) {
                const auto area = regions[i].value_or(bounds).intersected(bounds);
                const auto& tile = frame.tiles[i];
                if (area.isEmpty() && tile.isNull()) { continue; }
                if (tile.size() != area.size() || tile.format() != QImage::Format_ARGB32
                    || tile.sizeInBytes() > maxPacket) { return 1; }
            }
        }
        if (out.status() != QDataStream::Ok || reply.size() > maxPacket) { return 1; }
        length = quint32(reply.size());
        if (!transfer(output, reinterpret_cast<char*>(&length), sizeof(length), true)
            || !transfer(output, reply.data(), length, true)) { return 1; }
        if (!frame.error.isEmpty()) { continue; }
        for (auto& tile : frame.tiles) {
            if (!transfer(output, reinterpret_cast<char*>(tile.bits()), DWORD(tile.sizeInBytes()), true)) {
                return 1;
            }
        }
    }
    return 0;
}

RegionFrame readInCaptureWorker(bool graphics, std::uintptr_t hwnd, const Regions& regions,
                                EveCaptureMetrics* metrics)
{
    static QThreadStorage<Worker*> workers;
    if (!workers.hasLocalData()) { workers.setLocalData(new Worker); }
    auto& worker = *workers.localData();
    QByteArray request;
    QDataStream out(&request, QIODevice::WriteOnly);
    out << graphics << bool(metrics) << quint64(hwnd);
    for (const auto& region : regions) { out << !region.has_value() << region.value_or(QRect{}); }
    return worker.capture(request, regions, metrics);
}
