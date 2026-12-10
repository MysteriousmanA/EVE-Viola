#include "platform/capture_worker.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QDeadlineTimer>
#include <QPointer>
#include <QProcess>
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QScopeGuard>
#include <QThreadStorage>
#include <qt_windows.h>

#include <atomic>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <utility>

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

// A request owns all its buffers. The caller can leave at its deadline even if
// the pipe is still draining a late reply for another request in this process.
struct Request {
    QDeadlineTimer deadline{captureTimeoutMs, Qt::PreciseTimer};
    Regions regions;
    bool profile{};
    EveCaptureMetrics metrics{};
    RegionFrame frame;
    QSemaphore ready;
    std::atomic_bool abandoned{};
    bool received{};
};

using Pending = std::shared_ptr<Request>;

// Only the pipe thread touches QProcess. Replies may arrive in either order.
// Retire a timed-out process immediately for new work, but give its other
// request the remainder of its own deadline before killing the process.
class Worker final : public QObject {
public:
    explicit Worker(QObject* parent) : QObject(parent)
    {
        timer.setSingleShot(true);
        timer.setTimerType(Qt::PreciseTimer);
        connect(&timer, &QTimer::timeout, this, &Worker::checkDeadlines);
        connect(&process, &QProcess::readyReadStandardOutput, this, &Worker::readReplies);
        connect(&process, &QProcess::finished, this, [this] { fail(); });
    }

    ~Worker() override
    {
        process.disconnect(this);
        if (process.state() != QProcess::NotRunning) {
            process.closeWriteChannel();
            if (!process.waitForFinished(250)) { process.kill(); }
        }
    }

    bool available()
    {
        checkDeadlines();
        return !retired;
    }

    void submit(const Pending& request, bool graphics, std::uintptr_t hwnd)
    {
        const auto id = ++nextId;
        pending.insert(id, request);
        if (process.state() == QProcess::NotRunning && !start(request->deadline)) {
            fail();
            return;
        }
        QByteArray packet;
        QDataStream out(&packet, QIODevice::WriteOnly);
        out << id << graphics << request->profile << quint64(hwnd);
        for (const auto& region : request->regions) {
            out << !region.has_value() << region.value_or(QRect{});
        }
        const quint32 size = quint32(packet.size());
        if (process.write(reinterpret_cast<const char*>(&size), sizeof(size)) != sizeof(size)
            || process.write(packet) != size) {
            fail();
            return;
        }
        checkDeadlines();
    }

private:
    bool start(QDeadlineTimer deadline)
    {
        const auto job = captureJob();
        if (!job || deadline.hasExpired()) { return false; }
        process.setStandardErrorFile(QProcess::nullDevice());
        process.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--capture-worker")});
        if (!process.waitForStarted(int(deadline.remainingTime()))) { return false; }
        const auto child = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(process.processId()));
        if (!child) { return false; }
        const auto close = qScopeGuard([&] { CloseHandle(child); });
        return AssignProcessToJobObject(job, child);
    }

    void fail()
    {
        if (closing) { return; }
        closing = retired = true;
        timer.stop();
        process.disconnect(this);
        if (process.state() != QProcess::NotRunning) { process.kill(); }
        for (const auto& request : std::as_const(pending)) { request->ready.release(); }
        pending.clear();
        deleteLater();
    }

    void checkDeadlines()
    {
        qint64 next = -1;
        for (const auto& request : std::as_const(pending)) {
            const auto remaining = request->deadline.remainingTime();
            if (!remaining || request->abandoned) { retired = true; }
            else if (next < 0 || remaining < next) { next = remaining; }
        }
        if (next >= 0) { timer.start(int(next)); }
        else if (retired) { fail(); }
        else { timer.stop(); }
    }

    bool beginReply(const QByteArray& header)
    {
        QDataStream in(header);
        in >> replyId;
        const auto request = pending.value(replyId);
        if (!request) { return false; }
        auto& frame = request->frame;
        in >> frame.error >> frame.borderStatus >> frame.clientSize;
        if (request->profile) {
            in.readRawData(reinterpret_cast<char*>(&request->metrics), sizeof(request->metrics));
        }
        if (in.status() != QDataStream::Ok || !in.atEnd()) { return false; }
        if (!frame.error.isEmpty()) { return true; }
        const QRect bounds(QPoint{}, frame.clientSize);
        if (bounds.isEmpty()) { return false; }
        for (const auto& region : std::as_const(request->regions)) {
            const auto area = region.value_or(bounds).intersected(bounds);
            if (area.isEmpty()) { frame.tiles.append(QImage{}); continue; }
            QImage tile(area.size(), QImage::Format_ARGB32);
            if (tile.isNull() || tile.sizeInBytes() > maxPacket) { return false; }
            frame.tiles.append(std::move(tile));
        }
        return true;
    }

    // Consume partial pipe reads directly into the final images. Never wait on
    // this thread for a complete frame, so the other deadline can still fire.
    void readReplies()
    {
        while (!closing) {
            if (!replyId) {
                if (!headerSize) {
                    if (process.bytesAvailable() < qint64(sizeof(headerSize))) { return; }
                    if (process.read(reinterpret_cast<char*>(&headerSize), sizeof(headerSize)) != sizeof(headerSize)
                        || !headerSize || headerSize > maxPacket) { fail(); return; }
                }
                if (process.bytesAvailable() < headerSize) { return; }
                if (!beginReply(process.read(headerSize))) { fail(); return; }
                headerSize = 0;
            }
            const auto request = pending.value(replyId);
            auto& tiles = request->frame.tiles;
            while (tileIndex < tiles.size()) {
                auto& tile = tiles[tileIndex];
                while (offset < tile.sizeInBytes()) {
                    if (!process.bytesAvailable()) { return; }
                    const auto n = process.read(reinterpret_cast<char*>(tile.bits()) + offset,
                                                tile.sizeInBytes() - offset);
                    if (n <= 0) { fail(); return; }
                    offset += n;
                }
                ++tileIndex;
                offset = 0;
            }
            pending.remove(replyId);
            replyId = 0;
            tileIndex = 0;
            request->received = !request->abandoned && !request->deadline.hasExpired();
            if (!request->received) { retired = true; }
            request->ready.release();
            checkDeadlines();
        }
    }

    QProcess process;
    QTimer timer;
    QHash<quint64, Pending> pending;
    quint64 nextId{}, replyId{};
    quint32 headerSize{};
    qsizetype tileIndex{}, offset{};
    bool retired{}, closing{};
};

class CaptureService {
public:
    CaptureService()
    {
        context->moveToThread(&thread);
        QObject::connect(&thread, &QThread::finished, context, &QObject::deleteLater);
        thread.start();
    }

    ~CaptureService()
    {
        thread.quit();
        thread.wait();
    }

    void submit(const Pending& request, bool graphics, std::uintptr_t hwnd)
    {
        QMetaObject::invokeMethod(context, [this, request, graphics, hwnd] {
            dispatch(request, graphics, hwnd);
        }, Qt::QueuedConnection);
    }

private:
    void dispatch(const Pending& request, bool graphics, std::uintptr_t hwnd)
    {
        if (request->deadline.hasExpired()) { return; }
        if (!worker) { worker = new Worker(context); }
        if (worker->available()) {
            worker->submit(request, graphics, hwnd);
            return;
        }
        // A sibling may still be finishing in the retired child. Queue behind
        // its teardown, without extending the deadline or starting a third capture.
        QObject::connect(worker, &QObject::destroyed, context, [this, request, graphics, hwnd] {
            dispatch(request, graphics, hwnd);
        }, Qt::QueuedConnection);
    }

    QThread thread;
    QObject* context = new QObject;
    QPointer<Worker> worker;
};

// The last sampling thread to expire releases the pipe thread and child too.
// No global event loop, permanent idle worker or polling is needed.
CaptureService& captureService()
{
    static QThreadStorage<std::shared_ptr<CaptureService>> local;
    if (!local.hasLocalData()) {
        static std::mutex mutex;
        static std::weak_ptr<CaptureService> shared;
        std::lock_guard lock(mutex);
        auto service = shared.lock();
        if (!service) {
            service = std::make_shared<CaptureService>();
            shared = service;
        }
        local.setLocalData(service);
    }
    return *local.localData();
}

bool sendReply(HANDLE output, quint64 id, RegionFrame& frame, const Regions& regions,
               const EveCaptureMetrics* metrics)
{
    QByteArray reply;
    QDataStream out(&reply, QIODevice::WriteOnly);
    out << id << frame.error << frame.borderStatus << frame.clientSize;
    if (metrics) { out.writeRawData(reinterpret_cast<const char*>(metrics), sizeof(*metrics)); }
    const QRect bounds(QPoint{}, frame.clientSize);
    if (frame.error.isEmpty()) {
        if (bounds.isEmpty() || frame.tiles.size() != regions.size()) { return false; }
        for (qsizetype i = 0; i < regions.size(); ++i) {
            const auto area = regions[i].value_or(bounds).intersected(bounds);
            const auto& tile = frame.tiles[i];
            if (area.isEmpty() && tile.isNull()) { continue; }
            if (tile.size() != area.size() || tile.format() != QImage::Format_ARGB32
                || tile.sizeInBytes() > maxPacket) { return false; }
        }
    }
    if (out.status() != QDataStream::Ok || reply.size() > maxPacket) { return false; }
    auto length = quint32(reply.size());
    if (!transfer(output, reinterpret_cast<char*>(&length), sizeof(length), true)
        || !transfer(output, reply.data(), length, true)) { return false; }
    if (frame.error.isEmpty()) {
        for (auto& tile : frame.tiles) {
            if (!transfer(output, reinterpret_cast<char*>(tile.bits()), DWORD(tile.sizeInBytes()), true)) {
                return false;
            }
        }
    }
    return true;
}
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
    const auto input = GetStdHandle(STD_INPUT_HANDLE);
    const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
    std::once_flag initializeGraphics;
    std::mutex replyMutex;
    // The native fallback caches a full-window DIB in thread-local storage.
    // Keep it reusable during successive fallback samples, but let its thread
    // expire even while WGC stays busy. The parent still admits only two calls.
    QThreadPool graphicsPool;
    QThreadPool originalPool;
    graphicsPool.setMaxThreadCount(2);
    originalPool.setMaxThreadCount(2);
    originalPool.setExpiryTimeout(8000);
    quint32 length{};
    while (transfer(input, reinterpret_cast<char*>(&length), sizeof(length), false)) {
        if (!length || length > maxPacket) { return 1; }
        QByteArray packet(length, Qt::Uninitialized);
        if (!transfer(input, packet.data(), length, false)) { return 1; }
        QDataStream in(packet);
        bool wgc{}, profile{};
        quint64 id{}, hwnd{};
        in >> id >> wgc >> profile >> hwnd;
        Regions regions;
        while (!in.atEnd()) {
            bool full{};
            QRect rect;
            in >> full >> rect;
            if (in.status() != QDataStream::Ok) { return 1; }
            regions.append(full ? std::nullopt : std::optional{rect});
        }
        if (!id || regions.isEmpty()) { return 1; }

        auto& pool = wgc ? graphicsPool : originalPool;
        pool.start([&, id, hwnd, wgc, profile, regions = std::move(regions)] {
            SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            EveCaptureMetrics metrics{};
            RegionFrame frame;
            try {
                if (wgc) {
                    std::call_once(initializeGraphics, [&] {
                        if (!graphics) { graphics = createGraphicsCaptureReader(); }
                    });
                    frame = graphics(hwnd, regions);
                } else {
                    frame = originalFrame(hwnd, regions, profile ? &metrics : nullptr);
                }
            } catch (...) {
                frame.error = QStringLiteral("截图异常");
            }
            // Captures run concurrently. Only serialize complete replies on the wire.
            std::lock_guard lock(replyMutex);
            if (!sendReply(output, id, frame, regions, profile ? &metrics : nullptr)) {
                // A partial packet cannot be resumed. Break the pipe for all
                // callers even if the other capture is blocked inside a driver.
                std::_Exit(1);
            }
        });
    }
    return 0;
}

RegionFrame readInCaptureWorker(bool graphics, std::uintptr_t hwnd, const Regions& regions,
                                EveCaptureMetrics* metrics)
{
    auto request = std::make_shared<Request>();
    request->regions = regions;
    request->profile = metrics != nullptr;
    captureService().submit(request, graphics, hwnd);
    if (!request->ready.tryAcquire(1, request->deadline) || !request->received) {
        // A Windows wait can return before the pipe thread's deadline timer
        // fires. A retry must not enter the same blocked process in that gap.
        request->abandoned = true;
        return {{}, {}, QStringLiteral("截图进程超时或中断")};
    }
    if (metrics) { *metrics = request->metrics; }
    return std::move(request->frame);
}
