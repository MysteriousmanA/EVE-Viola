#include "platform/native_gateway.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include <utility>

#include <QScopeGuard>
#include <QJsonObject>
#include <QtConcurrent/QtConcurrentRun>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

#include "platform/window_catalog.h"
#include "platform/capture_worker.h"
#include "runtime/runtime_logger.h"
#include "runtime/performance_recorder.h"

namespace {

[[nodiscard]] std::string exceptionMessage(
    const QString& operation,
    std::int32_t status)
{
    return QStringLiteral("%1失败，原生状态码 %2")
        .arg(operation)
        .arg(status)
        .toUtf8()
        .toStdString();
}

void checkStatus(std::int32_t status, const QString& operation)
{
    if (status != 0) {
        throw NativeException(operation, status);
    }
}

void recordCaptureMetrics(const EveCaptureMetrics& metrics, std::uintptr_t hwnd, std::int32_t status)
{
    PerformanceRecorder::record("native.capture_total", metrics.total_ns, hwnd, metrics.bytes, status != 0);
    if (metrics.succeeded != 0) {
        PerformanceRecorder::record("native.setup", metrics.setup_ns, hwnd);
        PerformanceRecorder::record("native.render", metrics.render_ns, hwnd);
        PerformanceRecorder::record("native.crop", metrics.crop_ns, hwnd);
        PerformanceRecorder::record("native.readback", metrics.readback_ns, hwnd, metrics.bytes);
        PerformanceRecorder::record("native.cleanup", metrics.cleanup_ns, hwnd);
        PerformanceRecorder::record("native.bitblt_fallback", 0, hwnd, metrics.used_bitblt_fallback);
    }
}

std::int32_t captureWithMetrics(
    const NativeFunctions& functions, std::uintptr_t hwnd,
    std::int32_t* width, std::int32_t* height, std::uint8_t** pixels)
{
    if (!PerformanceRecorder::enabled() || functions.captureWindowProfiled == nullptr) {
        return functions.captureWindow(hwnd, width, height, pixels);
    }
    EveCaptureMetrics metrics{};
    const auto status = functions.captureWindowProfiled(hwnd, width, height, pixels, &metrics);
    recordCaptureMetrics(metrics, hwnd, status);
    return status;
}

struct WindowListDeleter {
    decltype(&eve_viola_free_window_list) freeWindowList{};

    void operator()(EveWindowInfo* items) const noexcept
    {
        freeWindowList(items);
    }
};


} // namespace

NativeFunctions NativeFunctions::linked() noexcept
{
    return NativeFunctions{
        eve_viola_api_version,
        eve_viola_enumerate_eve_windows,
        eve_viola_free_window_list,
        eve_viola_thumbnail_create,
        eve_viola_thumbnail_source_size,
        eve_viola_thumbnail_update,
        eve_viola_thumbnail_destroy,
        eve_viola_activate_window,
        eve_viola_capture_window,
        eve_viola_free_pixels,
        eve_viola_capture_window_profiled,
        eve_viola_capture_frame,
        eve_viola_release_frame,
        eve_viola_resume_thumbnail_source,
#ifdef Q_OS_WIN
        [](std::uintptr_t hwnd) -> QSize {
            RECT client{};
            if (!GetClientRect(reinterpret_cast<HWND>(hwnd), &client)) { return {}; }
            return QSize(client.right - client.left, client.bottom - client.top);
        },
#endif
    };
}

bool NativeFunctions::isComplete() const noexcept
{
    return apiVersion != nullptr
        && enumerateWindows != nullptr
        && freeWindowList != nullptr
        && createThumbnail != nullptr
        && thumbnailSourceSize != nullptr
        && updateThumbnail != nullptr
        && destroyThumbnail != nullptr
        && activateWindow != nullptr
        && captureWindow != nullptr
        && freePixels != nullptr;
}

NativeException::NativeException(
    QString operation,
    std::int32_t status,
    std::optional<std::uintptr_t> observedForegroundHwnd)
    : std::runtime_error(exceptionMessage(operation, status))
    , operation_(std::move(operation))
    , status_(status)
    , observedForegroundHwnd_(observedForegroundHwnd)
{
}

const QString& NativeException::operation() const noexcept
{
    return operation_;
}

std::int32_t NativeException::status() const noexcept
{
    return status_;
}

std::optional<std::uintptr_t> NativeException::observedForegroundHwnd() const noexcept
{
    return observedForegroundHwnd_;
}

ThumbnailHandle::ThumbnailHandle(
    Operations operations,
    std::uintptr_t handle) noexcept
    : operations_(operations)
    , handle_(handle)
{
}

ThumbnailHandle::~ThumbnailHandle() noexcept
{
    reset();
}

ThumbnailHandle::ThumbnailHandle(ThumbnailHandle&& other) noexcept
    : operations_(other.operations_)
    , handle_(std::exchange(other.handle_, 0))
{
}

ThumbnailHandle& ThumbnailHandle::operator=(ThumbnailHandle&& other) noexcept
{
    if (this != &other) {
        reset();
        operations_ = other.operations_;
        handle_ = std::exchange(other.handle_, 0);
    }
    return *this;
}

bool ThumbnailHandle::isValid() const noexcept
{
    return handle_ != 0;
}

std::uintptr_t ThumbnailHandle::nativeHandle() const noexcept
{
    return handle_;
}

QSize ThumbnailHandle::sourceSize() const
{
    std::int32_t width = 0;
    std::int32_t height = 0;
    checkStatus(
        operations_.sourceSize(handle_, &width, &height),
        QStringLiteral("读取源窗口尺寸"));
    // DWM reports the whole window, but the thumbnail and pixel capture use only the client.
    const QSize frame(width, height);
    if (operations_.clientSize) {
        return frame.boundedTo(operations_.clientSize(operations_.sourceHwnd));
    }
    return frame;
}

void ThumbnailHandle::update(
    const QRect& source,
    const QRect& destination,
    std::uint8_t opacity,
    bool visible) const
{
    const PerformanceScope timing("dwm.update_api");
    const EveRect sourceRect{
        source.left(),
        source.top(),
        source.left() + source.width(),
        source.top() + source.height(),
    };
    const EveRect rect{
        destination.left(),
        destination.top(),
        destination.left() + destination.width(),
        destination.top() + destination.height(),
    };
    checkStatus(
        operations_.update(handle_, sourceRect, rect, opacity, visible ? 1 : 0),
        QStringLiteral("更新 DWM 小窗"));
}

void ThumbnailHandle::reset() noexcept
{
    const auto handle = std::exchange(handle_, 0);
    if (handle != 0 && operations_.destroy != nullptr) {
        static_cast<void>(operations_.destroy(handle));
    }
}

NativeGateway::NativeGateway(NativeFunctions functions)
    : functions_(functions)
{
    manualActivationPool_.setMaxThreadCount(1);
    if (!functions_.isComplete()) {
        throw NativeException(QStringLiteral("native function table"), -1);
    }
    const auto version = functions_.apiVersion();
    if (version != kExpectedNativeApiVersion) {
        throw NativeException(
            QStringLiteral("API version"),
            static_cast<std::int32_t>(version));
    }
}

QList<WindowInfo> NativeGateway::listEveWindows() const
{
    EveWindowInfo* rawItems = nullptr;
    std::uint32_t count = 0;
    checkStatus(
        functions_.enumerateWindows(&rawItems, &count),
        QStringLiteral("enumerate windows"));

    if (rawItems == nullptr) {
        functions_.freeWindowList(nullptr);
        return {};
    }

    const std::unique_ptr<EveWindowInfo[], WindowListDeleter> items(
        rawItems,
        WindowListDeleter{functions_.freeWindowList});
    QList<WindowInfo> windows;
    windows.reserve(static_cast<qsizetype>(count));
    for (std::uint32_t index = 0; index < count; ++index) {
        const auto& record = items[index];
        const auto* end = std::find(
            std::begin(record.title),
            std::end(record.title),
            L'\0');
        const auto length = static_cast<qsizetype>(end - std::begin(record.title));
        windows.append(WindowInfo{
            record.hwnd,
            QString::fromWCharArray(record.title, length),
        });
    }
    return windows;
}

WindowCatalog& NativeGateway::windowCatalog()
{
    if (!windowCatalog_) {
        windowCatalog_ = std::make_unique<WindowCatalog>([this] { return listEveWindows(); });
    }
    return *windowCatalog_;
}

ThumbnailHandle NativeGateway::createThumbnail(
    std::uintptr_t destinationHwnd,
    std::uintptr_t sourceHwnd) const
{
    std::uintptr_t handle = 0;
    checkStatus(
        functions_.createThumbnail(destinationHwnd, sourceHwnd, &handle),
        QStringLiteral("注册 DWM 小窗"));
    return ThumbnailHandle({
        functions_.thumbnailSourceSize, functions_.updateThumbnail, functions_.destroyThumbnail,
        functions_.clientSize, sourceHwnd,
    }, handle);
}

void NativeGateway::resumeThumbnailSource(std::uintptr_t hwnd) const
{
    if (functions_.resumeThumbnailSource != nullptr) {
        checkStatus(functions_.resumeThumbnailSource(hwnd), QStringLiteral("恢复后台预览源窗口"));
    }
}

std::uintptr_t NativeGateway::activateWindow(std::uintptr_t hwnd) const
{
    std::uintptr_t observedForegroundHwnd = 0;
    const std::int32_t status = functions_.activateWindow(
        hwnd, &observedForegroundHwnd);
    if (status != 0) {
        throw NativeException(
            QStringLiteral("激活 EVE 窗口"), status, observedForegroundHwnd);
    }
    return observedForegroundHwnd;
}

QFuture<std::optional<NativeException>> NativeGateway::activateWindowAsync(std::uintptr_t hwnd)
{
    // Copy the native function pointer so the task never dereferences a replica
    // or gateway. The pool drains before the gateway's other members are destroyed.
    return QtConcurrent::run(&manualActivationPool_,
        [activate = functions_.activateWindow, hwnd]() -> std::optional<NativeException> {
            std::uintptr_t observed = 0;
            const auto status = activate(hwnd, &observed);
            if (status != 0) {
                return NativeException(QStringLiteral("激活 EVE 窗口"), status, observed);
            }
            return std::nullopt;
        });
}

NativeGateway::~NativeGateway() = default;

QSize NativeGateway::clientSize(std::uintptr_t hwnd) const
{
    return functions_.clientSize ? functions_.clientSize(hwnd) : QSize{};
}

QImage NativeGateway::captureWindow(std::uintptr_t hwnd) const
{
    const PerformanceScope timing("capture.freeze_total", hwnd);
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::uint8_t* pixels = nullptr;
    const std::int32_t status = captureWithMetrics(functions_, hwnd, &width, &height, &pixels);
    const auto releasePixels = qScopeGuard([this, &pixels, hwnd] {
        if (pixels != nullptr) {
            const PerformanceScope releaseTiming("capture.release", hwnd);
            functions_.freePixels(pixels);
        }
    });
    checkStatus(status, QStringLiteral("捕获窗口画面"));
    if (pixels == nullptr || width <= 0 || height <= 0) {
        throw NativeException(QStringLiteral("捕获窗口画面"), -4);
    }

    QImage image(
        pixels, width, height, width * 4, QImage::Format_RGB32);
    const PerformanceScope copyTiming("capture.freeze_copy", hwnd);
    const QImage copy = image.copy();
    return copy;
}

std::function<QImage(std::uintptr_t)> NativeGateway::frameCaptureFunction() const
{
    // The worker owns only a function table; it never borrows a UI service.
    return [functions = functions_](std::uintptr_t hwnd) {
        NativeGateway gateway(functions);
        return gateway.captureWindow(hwnd);
    };
}

PlannedStatisticsCapture NativeGateway::statisticsCaptureFunction() const
{
    return [this](std::uintptr_t hwnd, const QList<PixelStatisticsRequest>& requests) {
        StatisticsCaptureBatch batch;
        batch.results = captureWindowStatisticsRequests(hwnd, requests, &batch.frameSize);
        return batch;
    };
}

QList<std::optional<PixelStatistics>> NativeGateway::captureWindowStatistics(
    std::uintptr_t hwnd,
    const QList<std::optional<QRect>>& regions,
    const QList<PixelColorTarget>& targets) const
{
    QList<PixelStatisticsRequest> requests;
    requests.reserve(regions.size());
    for (const auto& region : regions) { requests.append({region, targets}); }
    return captureWindowStatisticsRequests(hwnd, requests);
}

QList<std::optional<PixelStatistics>> NativeGateway::captureWindowStatisticsRequests(
    std::uintptr_t hwnd, const QList<PixelStatisticsRequest>& requests,
    QSize* capturedFrameSize) const
{
    if (capturedFrameSize) { *capturedFrameSize = {}; }
    if (requests.isEmpty()) { return {}; }
    const PerformanceScope timing("statistics.total", hwnd);
    // Share a single captured frame and scan each distinct region only once.
    QList<std::optional<QRect>> uniqueRegions;
    QList<QList<PixelColorTarget>> regionTargets;
    QList<qsizetype> resultRegionIndexes;
    uniqueRegions.reserve(requests.size());
    resultRegionIndexes.reserve(requests.size());
    for (const auto& request : requests) {
        const auto existing = std::find(uniqueRegions.cbegin(), uniqueRegions.cend(), request.region);
        const qsizetype index = existing - uniqueRegions.cbegin();
        if (existing == uniqueRegions.cend()) {
            uniqueRegions.append(request.region);
            regionTargets.append(QList<PixelColorTarget>{});
        }
        resultRegionIndexes.append(index);
        for (const auto& target : request.targets) {
            if (!regionTargets[index].contains(target)) { regionTargets[index].append(target); }
        }
    }
    // When any request needs the whole client, all scans can share its single readback.
    const bool full = uniqueRegions.contains(std::nullopt);
    std::optional<RegionFrame> tiles;
    const auto regions = full ? QList<std::optional<QRect>>{std::nullopt} : uniqueRegions;
    if (readback_.enabled()) {
        RegionReader reader = functions_.readRegions;
        if (functions_.isolateStatistics) {
            reader = [](auto source, const auto& areas) {
                return readInCaptureWorker(true, source, areas);
            };
        }
        tiles = readback_.tryRead(reader, hwnd, regions);
    }
    if (!tiles && functions_.isolateStatistics) {
        EveCaptureMetrics metrics{};
        const bool profile = PerformanceRecorder::enabled();
        tiles = readInCaptureWorker(false, hwnd, regions, profile ? &metrics : nullptr);
        const bool failed = !tiles->error.isEmpty();
        if (profile) { recordCaptureMetrics(metrics, hwnd, failed ? -4 : 0); }
        if (failed) {
            RuntimeLogger::writeEvent(QStringLiteral("statistics_capture_failed"), {
                {QStringLiteral("source_hwnd"), RuntimeLogger::formatWindowHandle(hwnd)},
                {QStringLiteral("reason"), tiles->error},
            });
            throw NativeException(tiles->error, -4);
        }
    }
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::uint8_t* pixels = nullptr;
    EveCaptureFrame frame{};
    const bool useFrame = functions_.captureFrame != nullptr && functions_.releaseFrame != nullptr;
    const auto releasePixels = qScopeGuard([this, &pixels, &frame, &tiles, useFrame, hwnd] {
        if (tiles) { return; }
        const PerformanceScope releaseTiming("capture.release", hwnd);
        if (useFrame) {
            functions_.releaseFrame(&frame);
        } else if (pixels != nullptr) {
            functions_.freePixels(pixels);
        }
    });
    std::int32_t status = 0;
    qsizetype stride = 0;
    const uchar* view = nullptr;
    if (tiles) {
        width = tiles->clientSize.width();
        height = tiles->clientSize.height();
        if (full) {
            view = tiles->tiles.first().constBits();
            stride = tiles->tiles.first().bytesPerLine();
        }
    } else if (useFrame) {
        EveCaptureMetrics metrics{};
        const bool profile = PerformanceRecorder::enabled();
        status = functions_.captureFrame(hwnd, &frame, profile ? &metrics : nullptr);
        width = frame.width;
        height = frame.height;
        stride = frame.bytes_per_line;
        view = frame.pixels;
        if (profile) { recordCaptureMetrics(metrics, hwnd, status); }
    } else {
        status = captureWithMetrics(functions_, hwnd, &width, &height, &pixels);
        stride = static_cast<qsizetype>(width) * 4;
        view = pixels;
    }
    checkStatus(status, QStringLiteral("捕获窗口画面"));
    if (!tiles && (view == nullptr || width <= 0 || height <= 0
        || stride < static_cast<qsizetype>(width) * 4)) {
        throw NativeException(QStringLiteral("捕获窗口画面"), -4);
    }

    // Each worker owns a bounded cache. Plans contain no pixels, HWNDs or frame
    // ownership, and are keyed by the complete color/tolerance specification.
    struct CachedPlan {
        QList<PixelColorTarget> targets;
        PixelStatisticsPlan plan;
    };
    thread_local QList<CachedPlan> cachedPlans;
    constexpr qsizetype maximumCachedPlans = 32;
    QList<std::optional<PixelStatistics>> uniqueResults;
    uniqueResults.reserve(uniqueRegions.size());
    for (qsizetype index = 0; index < uniqueRegions.size(); ++index) {
        const auto& targets = regionTargets[index];
        auto cached = std::find_if(cachedPlans.cbegin(), cachedPlans.cend(),
            [&targets](const auto& entry) { return entry.targets == targets; });
        if (cached == cachedPlans.cend()) {
            if (cachedPlans.size() >= maximumCachedPlans) { cachedPlans.removeFirst(); }
            cachedPlans.append({targets, compilePixelStatisticsPlan(targets)});
            cached = cachedPlans.cend() - 1;
        }
        const qint64 startNs = PerformanceRecorder::enabled() ? PerformanceRecorder::nowNs() : 0;
        PixelStatistics statistics;
        if (tiles && !full) {
            const QImage& tile = tiles->tiles.at(index);
            if (!tile.isNull()) {
                statistics = calculatePlannedPixelStatistics(tile.constBits(), tile.width(),
                    tile.height(), tile.bytesPerLine(), std::nullopt, cached->plan);
            }
        } else {
            statistics = calculatePlannedPixelStatistics(
                view, width, height, stride, uniqueRegions[index], cached->plan);
        }
        if (startNs != 0) {
            PerformanceRecorder::record("statistics.scan", PerformanceRecorder::nowNs() - startNs,
                                        hwnd, static_cast<quint64>(statistics.pixelCount));
        }
        if (statistics.pixelCount == 0) {
            uniqueResults.append(std::nullopt);
        } else {
            uniqueResults.append(statistics);
        }
    }

    QList<std::optional<PixelStatistics>> results;
    results.reserve(requests.size());
    for (const qsizetype index : resultRegionIndexes) {
        results.append(uniqueResults.at(index));
    }
    if (capturedFrameSize) { *capturedFrameSize = QSize(width, height); }
    return results;
}
