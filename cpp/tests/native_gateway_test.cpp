#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <memory>
#include <type_traits>

#include <QSemaphore>
#include <QtTest>
#include <QtConcurrent/QtConcurrentRun>
#include <qt_windows.h>

#include "platform/capture_worker.h"
#include "platform/native_gateway.h"
#include "app/activation_coordinator.h"

namespace {

struct FakeState {
    std::uint32_t version{3};
    std::int32_t enumerateStatus{0};
    EveWindowInfo records[2]{};
    std::uint32_t recordCount{0};
    int freeCount{0};
    std::int32_t createStatus{0};
    std::uintptr_t createdHandle{707};
    std::int32_t sourceSizeStatus{0};
    std::int32_t width{1920};
    std::int32_t height{1080};
    std::int32_t updateStatus{0};
    EveRect lastRect{};
    EveRect lastSource{};
    std::uint8_t lastOpacity{0};
    std::int32_t lastVisible{0};
    std::int32_t destroyStatus{0};
    int destroyCount{0};
    std::uintptr_t destroyedHandle{0};
    std::int32_t activateStatus{0};
    int activateCount{0};
    std::uintptr_t activatedHwnd{0};
    std::uintptr_t observedForegroundHwnd{0xfeed};
    int captureCount{0};
    int pixelFreeCount{0};
    std::int32_t captureStatus{0};
    int frameCaptureCount{0};
    int regionReads{0};
    qsizetype tileCount{0};
    int frameReleaseCount{0};
    int frameStride{48};
};

FakeState* state = nullptr;

std::uint32_t fakeVersion()
{
    return state->version;
}

std::int32_t fakeEnumerate(EveWindowInfo** items, std::uint32_t* count)
{
    if (state->enumerateStatus == 0) {
        *items = state->recordCount == 0 ? nullptr : state->records;
        *count = state->recordCount;
    }
    return state->enumerateStatus;
}

void fakeFree(EveWindowInfo*)
{
    ++state->freeCount;
}

std::int32_t fakeCreate(
    std::uintptr_t,
    std::uintptr_t,
    std::uintptr_t* thumbnail)
{
    if (state->createStatus == 0) {
        *thumbnail = state->createdHandle;
    }
    return state->createStatus;
}

std::int32_t fakeSourceSize(
    std::uintptr_t,
    std::int32_t* width,
    std::int32_t* height)
{
    if (state->sourceSizeStatus == 0) {
        *width = state->width;
        *height = state->height;
    }
    return state->sourceSizeStatus;
}

std::int32_t fakeUpdate(
    std::uintptr_t,
    EveRect source,
    EveRect destination,
    std::uint8_t opacity,
    std::int32_t visible)
{
    state->lastSource = source;
    state->lastRect = destination;
    state->lastOpacity = opacity;
    state->lastVisible = visible;
    return state->updateStatus;
}

std::int32_t fakeDestroy(std::uintptr_t thumbnail)
{
    ++state->destroyCount;
    state->destroyedHandle = thumbnail;
    return state->destroyStatus;
}

std::int32_t fakeActivate(
    std::uintptr_t hwnd,
    std::uintptr_t* observedForegroundHwnd)
{
    ++state->activateCount;
    state->activatedHwnd = hwnd;
    *observedForegroundHwnd = state->observedForegroundHwnd;
    return state->activateStatus;
}

std::int32_t fakeCapture(
    std::uintptr_t,
    std::int32_t* width,
    std::int32_t* height,
    std::uint8_t** pixels)
{
    ++state->captureCount;
    constexpr std::int32_t w = 8;
    constexpr std::int32_t h = 6;
    auto* buffer = new std::uint8_t[static_cast<std::size_t>(w) * h * 4];
    std::fill(buffer, buffer + static_cast<std::size_t>(w) * h * 4, 0x11);
    auto* colors = reinterpret_cast<QRgb*>(buffer);
    colors[0] = qRgb(255, 0, 0);
    colors[1] = qRgb(255, 255, 255);
    *width = w;
    *height = h;
    *pixels = buffer;
    return state->captureStatus;
}

void fakeFreePixels(std::uint8_t* pixels)
{
    ++state->pixelFreeCount;
    delete[] pixels;
}

std::int32_t fakeCaptureFrame(std::uintptr_t, EveCaptureFrame* frame, EveCaptureMetrics*)
{
    ++state->frameCaptureCount;
    auto* colors = new QRgb[12 * 6];
    std::fill(colors, colors + 12 * 6, qRgb(255, 255, 255));
    for (int y = 0; y < 6; ++y) {
        std::fill(colors + 12 * y, colors + 12 * y + 8, qRgb(0, 0, 0));
    }
    colors[0] = qRgb(255, 0, 0);
    colors[1] = qRgb(255, 255, 255);
    *frame = EveCaptureFrame{8, 6, state->frameStride,
                             reinterpret_cast<const std::uint8_t*>(colors),
                             reinterpret_cast<std::uintptr_t>(colors)};
    return state->captureStatus;
}

void fakeReleaseFrame(EveCaptureFrame* frame)
{
    ++state->frameReleaseCount;
    delete[] reinterpret_cast<QRgb*>(frame->owner);
    *frame = {};
}

NativeFunctions fakeFunctions()
{
    return NativeFunctions{
        fakeVersion,
        fakeEnumerate,
        fakeFree,
        fakeCreate,
        fakeSourceSize,
        fakeUpdate,
        fakeDestroy,
        fakeActivate,
        fakeCapture,
        fakeFreePixels,
    };
}

void setTitle(EveWindowInfo& record, const wchar_t* title)
{
    const auto length = std::min<std::size_t>(std::wcslen(title), 511);
    std::wmemcpy(record.title, title, length);
    record.title[length] = L'\0';
}

// Encode the test process in the fake HWND so parallel test runs never share gates.
enum class GatedRead : std::uintptr_t { Slow = 1, Stuck, Survivor };

struct CaptureGate {
    using Event = std::unique_ptr<void, decltype(&CloseHandle)>;

    explicit CaptureGate(GatedRead read)
        : CaptureGate((std::uintptr_t(QCoreApplication::applicationPid()) << 16)
                      | static_cast<std::uintptr_t>(read)) {}
    explicit CaptureGate(std::uintptr_t source)
        : hwnd(source), entered(event(QStringLiteral("entered"))), resume(event(QStringLiteral("resume"))) {}

    Event event(const QString& name) const
    {
        const auto key = QStringLiteral("Local\\EveViolaCaptureTest-%1-%2").arg(hwnd).arg(name).toStdWString();
        return Event(CreateEventW(nullptr, TRUE, FALSE, key.c_str()), &CloseHandle);
    }

    bool waitForEntry() const { return WaitForSingleObject(entered.get(), 5000) == WAIT_OBJECT_0; }
    void release() const { SetEvent(resume.get()); }

    std::uintptr_t hwnd;
    Event entered;
    Event resume;
};

} // namespace

class NativeGatewayTest final : public QObject {
    Q_OBJECT

private slots:
    void init()
    {
        state = &state_;
    }

    void cleanup()
    {
        state = nullptr;
        state_ = FakeState{};
    }

    void rejectsIncompatibleApiVersion()
    {
        state_.version = 9;

        try {
            NativeGateway gateway(fakeFunctions());
            Q_UNUSED(gateway);
            QFAIL("Expected NativeException");
        } catch (const NativeException& error) {
            QCOMPARE(error.operation(), QStringLiteral("API version"));
            QCOMPARE(error.status(), std::int32_t{9});
        }
    }

    void convertsFixedUtf16TitlesAndFreesList()
    {
        state_.recordCount = 2;
        state_.records[0].hwnd = 101;
        setTitle(state_.records[0], L"EVE Online - Alpha");
        state_.records[1].hwnd = 202;
        setTitle(state_.records[1], L"EVE Online - \u8d1d\u5854");
        NativeGateway gateway(fakeFunctions());

        const auto windows = gateway.listEveWindows();

        QCOMPARE(windows.size(), 2);
        QCOMPARE(windows[0].hwnd, std::uintptr_t{101});
        QCOMPARE(windows[0].title, QStringLiteral("EVE Online - Alpha"));
        QCOMPARE(windows[1].title, QStringLiteral("EVE Online - \u8d1d\u5854"));
        QCOMPARE(state_.freeCount, 1);
    }

    void supportsAnEmptyEnumeration()
    {
        NativeGateway gateway(fakeFunctions());

        QVERIFY(gateway.listEveWindows().isEmpty());
        QCOMPARE(state_.freeCount, 1);
    }

    void preservesSignedFailureStatus()
    {
        state_.enumerateStatus = -3;
        NativeGateway gateway(fakeFunctions());

        try {
            static_cast<void>(gateway.listEveWindows());
            QFAIL("Expected NativeException");
        } catch (const NativeException& error) {
            QCOMPARE(error.operation(), QStringLiteral("enumerate windows"));
            QCOMPARE(error.status(), std::int32_t{-3});
        }
    }

    void activatesTheRequestedWindowAndPreservesFailures()
    {
        NativeGateway gateway(fakeFunctions());

        QCOMPARE(gateway.activateWindow(0x1234), state_.observedForegroundHwnd);

        QCOMPARE(state_.activateCount, 1);
        QCOMPARE(state_.activatedHwnd, std::uintptr_t{0x1234});

        state_.activateStatus = -5;
        try {
            gateway.activateWindow(0x5678);
            QFAIL("Expected NativeException");
        } catch (const NativeException& error) {
            QCOMPARE(error.operation(), QStringLiteral("激活 EVE 窗口"));
            QCOMPARE(error.status(), std::int32_t{-5});
            QVERIFY(error.observedForegroundHwnd().has_value());
            QCOMPARE(*error.observedForegroundHwnd(), state_.observedForegroundHwnd);
        }
    }

    void throttlesActivationUntilCooldownExpires()
    {
        NativeGateway gateway(fakeFunctions());

        ActivationCoordinator activation([&gateway](std::uintptr_t hwnd) { return gateway.activateWindow(hwnd); });

        QVERIFY(activation.activateWindowWithCooldown(0x1234, 100));
        QVERIFY(!activation.activateWindowWithCooldown(0x5678, 100));
        QCOMPARE(state_.activateCount, 1);
        QCOMPARE(state_.activatedHwnd, std::uintptr_t{0x1234});

        QTest::qWait(120);

        QVERIFY(activation.activateWindowWithCooldown(0x5678, 100));
        QCOMPARE(state_.activateCount, 2);
        QCOMPARE(state_.activatedHwnd, std::uintptr_t{0x5678});
    }

    void ownsThumbnailExactlyOnceAcrossMoves()
    {
        static_assert(!std::is_copy_constructible_v<ThumbnailHandle>);
        static_assert(!std::is_copy_assignable_v<ThumbnailHandle>);
        static_assert(std::is_move_constructible_v<ThumbnailHandle>);
        NativeGateway gateway(fakeFunctions());

        {
            auto first = gateway.createThumbnail(11, 22);
            auto second = std::move(first);
            QVERIFY(!first.isValid());
            QVERIFY(second.isValid());
            QCOMPARE(second.nativeHandle(), std::uintptr_t{707});
        }

        QCOMPARE(state_.destroyCount, 1);
        QCOMPARE(state_.destroyedHandle, std::uintptr_t{707});
    }

    void thumbnailSizeExcludesWindowChromeAndRespectsDwmBounds()
    {
        auto functions = fakeFunctions();
        functions.clientSize = [](std::uintptr_t hwnd) {
            return hwnd == 22 ? QSize(2000, 1051) : QSize{};
        };
        NativeGateway gateway(functions);
        auto thumbnail = gateway.createThumbnail(11, 22);
        QCOMPARE(thumbnail.sourceSize(), QSize(1920, 1051));
        QVERIFY(gateway.createThumbnail(11, 23).sourceSize().isEmpty());
    }

    void readsSizeUpdatesAndCleansUpAfterFailure()
    {
        NativeGateway gateway(fakeFunctions());

        {
            auto thumbnail = gateway.createThumbnail(11, 22);
            QCOMPARE(thumbnail.sourceSize(), QSize(1920, 1080));
            thumbnail.update(QRect(0, 0, 1920, 1080), QRect(3, 4, 640, 360), 201, true);
            QCOMPARE(state_.lastSource.left, 0);
            QCOMPARE(state_.lastSource.top, 0);
            QCOMPARE(state_.lastSource.right, 1920);
            QCOMPARE(state_.lastSource.bottom, 1080);
            QCOMPARE(state_.lastRect.left, 3);
            QCOMPARE(state_.lastRect.top, 4);
            QCOMPARE(state_.lastRect.right, 643);
            QCOMPARE(state_.lastRect.bottom, 364);
            QCOMPARE(state_.lastOpacity, std::uint8_t{201});
            QCOMPARE(state_.lastVisible, 1);
            state_.sourceSizeStatus = -7;
            QVERIFY_EXCEPTION_THROWN(
                static_cast<void>(thumbnail.sourceSize()), NativeException);
        }

        QCOMPARE(state_.destroyCount, 1);
    }

    void capturesWindowPixelsIntoImage()
    {
        NativeGateway gateway(fakeFunctions());

        const QImage image = gateway.captureWindow(123);

        QCOMPARE(image.size(), QSize(8, 6));
        QVERIFY(!image.isNull());
    }

    void capturesOnceForMultipleStatisticsRegionsAndFreesOnce()
    {
        NativeGateway gateway(fakeFunctions());

        const auto results = gateway.captureWindowStatistics(
            123,
            {QRect(0, 0, 1, 1), QRect(1, 0, 1, 1), std::nullopt});

        QCOMPARE(results.size(), 3);
        QCOMPARE(state_.captureCount, 1);
        QCOMPARE(state_.pixelFreeCount, 1);
        QVERIFY(results[0].has_value());
        QCOMPARE(results[0]->redCount, qsizetype{1});
        QCOMPARE(results[1]->whiteCount, qsizetype{1});
        QCOMPARE(results[2]->pixelCount, qsizetype{48});
    }

    void mergesTargetsOnlyForMatchingRegionsAndRefreshesCachedTolerance()
    {
        NativeGateway gateway(fakeFunctions());
        const PixelColorTarget red{QStringLiteral("#ff0000"), 0};
        const PixelColorTarget white{QStringLiteral("#ffffff"), 0};
        const PixelColorTarget black{QStringLiteral("#000000"), 0};
        const QRect first(0, 0, 1, 1), second(1, 0, 1, 1);
        const auto requests = QList<PixelStatisticsRequest>{
            {first, {red}}, {second, {white}}, {first, {black}}};
        for (int repeat = 0; repeat < 2; ++repeat) {
            const auto results = gateway.captureWindowStatisticsRequests(123, requests);
            QCOMPARE(results.size(), 3);
            QCOMPARE(results[0]->count(red), qsizetype{1});
            QCOMPARE(results[0]->count(black), qsizetype{0});
            QCOMPARE(results[0]->count(white), qsizetype{-1});
            QCOMPARE(results[1]->count(white), qsizetype{1});
            QCOMPARE(results[1]->count(red), qsizetype{-1});
            QCOMPARE(results[2]->count(red), qsizetype{1});
            QCOMPARE(results[2]->colors.size(), 2);
        }
        QCOMPARE(state_.captureCount, 2);
        QCOMPARE(state_.pixelFreeCount, 2);
        const PixelColorTarget broadRed{red.color, 255};
        const auto changed = gateway.captureWindowStatisticsRequests(123, {{second, {broadRed}}});
        QCOMPARE(changed[0]->count(broadRed), qsizetype{1});
        const auto restored = gateway.captureWindowStatisticsRequests(123, {{second, {red}}});
        QCOMPARE(restored[0]->count(red), qsizetype{0});
    }

    void freesUnexpectedPixelsWhenNativeCaptureReportsFailure()
    {
        state_.captureStatus = -4;
        NativeGateway gateway(fakeFunctions());

        QVERIFY_EXCEPTION_THROWN(
            static_cast<void>(gateway.captureWindowStatistics(123, {std::nullopt})),
            NativeException);

        QCOMPARE(state_.captureCount, 1);
        QCOMPARE(state_.pixelFreeCount, 1);
    }

    void graphicsCaptureSharesRegionsClipsEdgesAndLeavesFreezeOnOriginalBackend()
    {
        auto functions = fakeFunctions();
        functions.readRegions = [](std::uintptr_t, const QList<std::optional<QRect>>& regions) {
            ++state->regionReads;
            state->tileCount = regions.size();
            QImage image(8, 6, QImage::Format_ARGB32);
            image.fill(Qt::white);
            image.setPixelColor(7, 5, Qt::red);
            RegionFrame result;
            result.clientSize = image.size();
            for (const auto& region : regions) {
                const auto area = region.value_or(image.rect()).intersected(image.rect());
                result.tiles.append(area.isEmpty() ? QImage{} : image.copy(area));
            }
            return result;
        };
        NativeGateway gateway(functions);
        QVERIFY(!gateway.regionReadback().enabled());
        gateway.regionReadback().setEnabled(true);
        const QRect edge(6, 5, 10, 10);
        const auto batch = gateway.statisticsCaptureFunction()(123, {
            {edge, {{QStringLiteral("#ff0000"), 0}}},
            {QRect(0, 0, 3, 2), {}}, {edge, {{QStringLiteral("#ffffff"), 0}}},
            {QRect(12, 0, 1, 1), {}}
        });
        QCOMPARE(batch.frameSize, QSize(8, 6));
        QCOMPARE(state_.regionReads, 1);
        QCOMPARE(state_.tileCount, 3);
        QCOMPARE(batch.results.size(), 4);
        QVERIFY(batch.results[0] && batch.results[1] && batch.results[2]);
        QCOMPARE(batch.results[0]->pixelCount, 2);
        QCOMPARE(batch.results[0]->count({QStringLiteral("#ff0000"), 0}), 1);
        QCOMPARE(batch.results[1]->whiteCount, 6);
        QCOMPARE(batch.results[2]->count({QStringLiteral("#ffffff"), 0}), 1);
        QVERIFY(!batch.results[3]);
        const auto mixed = gateway.captureWindowStatistics(123, {edge, std::nullopt});
        QCOMPARE(state_.tileCount, 1);
        QCOMPARE(mixed[0]->redCount, 1);
        QCOMPARE(mixed[1]->pixelCount, 48);
        QCOMPARE(state_.captureCount, 0);
        QVERIFY(!gateway.frameCaptureFunction()(123).isNull());
        QCOMPARE(state_.captureCount, 1);
        gateway.regionReadback().setEnabled(false);
        QCOMPARE(gateway.captureWindowStatistics(123, {edge})[0]->redCount, 0);
        QCOMPARE(state_.captureCount, 2);
        QCOMPARE(state_.regionReads, 2);
    }

    void borderPermissionChangesDoNotInterruptWgcOrTriggerFallback()
    {
        auto functions = fakeFunctions();
        QString borderStatus;
        functions.readRegions = [&](std::uintptr_t, const QList<std::optional<QRect>>&) {
            QImage tile(2, 1, QImage::Format_ARGB32);
            tile.fill(Qt::white);
            return RegionFrame{QSize(8, 6), {tile}, {}, borderStatus};
        };
        NativeGateway gateway(functions);
        gateway.regionReadback().setEnabled(true);
        QSignalSpy status(&gateway.regionReadback(), &RegionReadback::statusChanged);
        for (const auto& message : {QStringLiteral("等待无边框授权"), QStringLiteral("未获无边框权限"),
                                    QStringLiteral("系统捕获边框保留"), QStringLiteral("已请求隐藏边框")}) {
            borderStatus = message;
            for (int i = 0; i < 2; ++i) {
                const auto result = gateway.captureWindowStatistics(123, {QRect(0, 0, 2, 1)});
                QVERIFY(result.first());
                QCOMPARE(result.first()->whiteCount, 2);
            }
            QCOMPARE(status.size(), 1);
            QVERIFY(status.takeFirst()[1].toString().contains(message));
        }
        QCOMPARE(state_.captureCount, 0);
    }

    void switchingBackDuringReadDiscardsTheOldTileAndStatus()
    {
        auto functions = fakeFunctions();
        NativeGateway* active = nullptr;
        functions.readRegions = [&](std::uintptr_t, const QList<std::optional<QRect>>&) {
            active->regionReadback().setEnabled(false);
            QImage tile(2, 1, QImage::Format_ARGB32);
            tile.fill(Qt::white);
            return RegionFrame{QSize(8, 6), {tile}, {}};
        };
        NativeGateway gateway(functions);
        active = &gateway;
        gateway.regionReadback().setEnabled(true);
        QSignalSpy status(&gateway.regionReadback(), &RegionReadback::statusChanged);
        const auto result = gateway.captureWindowStatistics(123, {QRect(0, 0, 2, 1)});
        QVERIFY(result.first());
        QCOMPARE(result.first()->redCount, 1);
        QCOMPARE(state_.captureCount, 1);
        QCOMPARE(status.size(), 0);
    }

    void stuckGraphicsSessionFallsBackAndNextSourceStillDeliversPixels()
    {
        auto functions = fakeFunctions();
        functions.readRegions = [](auto hwnd, const auto& regions) {
            return readInCaptureWorker(true, hwnd, regions);
        };
        NativeGateway gateway(functions);
        auto& readback = gateway.regionReadback();
        readback.setEnabled(true);
        QSignalSpy status(&readback, &RegionReadback::statusChanged);
        const QList<std::optional<QRect>> regions{QRect(0, 0, 2, 1), QRect(10, 10, 1, 1)};
        QThreadPool pool;
        pool.setMaxThreadCount(1);
        const auto sample = [&](std::uintptr_t hwnd) {
            // QFuture::result may run a queued task on the test thread. Keep
            // the service lifetime tied to the sampling pool, as in production.
            QSemaphore started;
            auto result = QtConcurrent::run(&pool, [&gateway, regions, hwnd, &started] {
                started.release();
                return gateway.captureWindowStatistics(hwnd, regions);
            });
            started.acquire();
            return result.result();
        };
        // The child never returns for 123. The same batch must still produce
        // the original backend's red/white counts and release the worker.
        const auto fallback = sample(123);
        QVERIFY(fallback.first());
        QCOMPARE(fallback.first()->redCount, 1);
        QCOMPARE(fallback.first()->whiteCount, 1);
        QVERIFY(!fallback.last());
        QCOMPARE(state_.captureCount, 1);
        QTRY_VERIFY(!status.isEmpty());
        QVERIFY(status.last()[1].toString().contains(QStringLiteral("超时")));
        const auto next = sample(456);
        QVERIFY(next.first());
        QCOMPARE(next.first()->whiteCount, 2);
        QVERIFY(!next.last());
        QCOMPARE(state_.captureCount, 1);
        QCOMPARE(sample(123).first()->redCount, 1);
        QCOMPARE(state_.captureCount, 2);
    }

    void overlappingRequestsShareOneChildAndReturnToTheirOwnCallers()
    {
        CaptureGate slow(GatedRead::Slow);
        QThreadPool pool;
        pool.setMaxThreadCount(2);
        auto pending = QtConcurrent::run(&pool, [hwnd = slow.hwnd] {
            return readInCaptureWorker(true, hwnd, {QRect(0, 0, 2, 1)});
        });
        QVERIFY(slow.waitForEntry());
        // The second reply must arrive while the first reader is still blocked.
        auto other = QtConcurrent::run(&pool, [] {
            return readInCaptureWorker(true, 456, {QRect(0, 0, 1, 2)});
        });
        QTRY_VERIFY(other.isFinished());
        const auto fast = other.result();
        slow.release();
        const auto first = pending.result();
        QVERIFY2(fast.error.isEmpty(), qPrintable(fast.error));
        QVERIFY2(first.error.isEmpty(), qPrintable(first.error));
        QVERIFY(first.borderStatus.toLongLong() > 0);
        QVERIFY(first.borderStatus.toLongLong() != QCoreApplication::applicationPid());
        QCOMPARE(fast.borderStatus, first.borderStatus);
        QCOMPARE(first.tiles.size(), 1);
        QCOMPARE(first.tiles.first().size(), QSize(2, 1));
        QCOMPARE(first.tiles.first().pixel(1, 0), qRgb(255, 0, 0));
        QCOMPARE(fast.tiles.size(), 1);
        QCOMPARE(fast.tiles.first().size(), QSize(1, 2));
        QCOMPARE(fast.tiles.first().pixel(0, 1), qRgb(255, 255, 255));

        // The service must not keep its child (and GPU device) alive after
        // the last sampling thread leaves the pool.
        const std::unique_ptr<void, decltype(&CloseHandle)> child(
            OpenProcess(SYNCHRONIZE, FALSE, first.borderStatus.toUInt()), &CloseHandle);
        QVERIFY(child);
        QVERIFY(pool.waitForDone(3000));
        QCOMPARE(WaitForSingleObject(child.get(), 3000), DWORD(WAIT_OBJECT_0));
    }

    void timeoutDoesNotDiscardAnotherInFlightReply()
    {
        CaptureGate stuck(GatedRead::Stuck);
        CaptureGate survivor(GatedRead::Survivor);
        QThreadPool pool;
        pool.setMaxThreadCount(2);
        const auto capture = [](std::uintptr_t hwnd) {
            return readInCaptureWorker(true, hwnd, {std::nullopt});
        };
        auto first = QtConcurrent::run(&pool, capture, stuck.hwnd);
        QVERIFY(stuck.waitForEntry());
        // Stagger the deadlines. Events establish the ordering, with no assertion
        // about how long either capture takes.
        QThread::msleep(600);
        auto second = QtConcurrent::run(&pool, capture, survivor.hwnd);
        QVERIFY(survivor.waitForEntry());
        const auto timeout = first.result();
        auto retry = QtConcurrent::run(&pool, capture, std::uintptr_t(456));
        survivor.release();
        const auto frame = second.result();
        const auto recovered = retry.result();
        QVERIFY(timeout.error.contains(QStringLiteral("超时")));
        QVERIFY2(frame.error.isEmpty(), qPrintable(frame.error));
        QCOMPARE(frame.tiles.size(), 1);
        QCOMPARE(frame.tiles.first().pixel(0, 0), qRgb(255, 0, 0));
        QVERIFY2(recovered.error.isEmpty(), qPrintable(recovered.error));
        QVERIFY(recovered.borderStatus != frame.borderStatus);
        QCOMPARE(recovered.tiles.first().pixel(0, 0), qRgb(255, 255, 255));
    }

    void bothBlockedWorkersRecoverAndTransferFullFrames()
    {
        QThreadPool pool;
        pool.setMaxThreadCount(2);
        const auto recover = [] {
            const auto timeout = readInCaptureWorker(true, 123, {std::nullopt});
            if (!timeout.error.contains(QStringLiteral("超时"))) { return false; }
            // Larger than the pipe buffer. A second request on the same pipe
            // must start at the next frame, with no bytes from the old one.
            for (int i = 0; i < 2; ++i) {
                const auto frame = readInCaptureWorker(true, 789, {std::nullopt});
                if (!frame.error.isEmpty() || frame.tiles.size() != 1
                    || frame.tiles.first().size() != QSize(640, 480)
                    || frame.tiles.first().pixel(639, 479) != qRgb(255, 255, 255)) { return false; }
            }
            return true;
        };
        auto first = QtConcurrent::run(&pool, recover);
        auto second = QtConcurrent::run(&pool, recover);
        QVERIFY(first.result());
        QVERIFY(second.result());
    }

    void failedOrIncompleteGraphicsCaptureFallsBackPerSourceAndRetriesAfterSwitch()
    {
        auto functions = fakeFunctions();
        functions.readRegions = [](std::uintptr_t hwnd, const QList<std::optional<QRect>>&) -> RegionFrame {
            ++state->regionReads;
            if (hwnd == 123) { return {{}, {}, QStringLiteral("timeout")}; }
            return {QSize(8, 6), {QImage(1, 1, QImage::Format_ARGB32)}, {}};
        };
        NativeGateway gateway(functions);
        gateway.regionReadback().setEnabled(true);
        QSignalSpy status(&gateway.regionReadback(), &RegionReadback::statusChanged);
        for (auto hwnd : {123, 123, 456}) {
            const auto result = gateway.captureWindowStatistics(hwnd, {QRect(0, 0, 2, 1)});
            QVERIFY(result.first());
            QCOMPARE(result.first()->redCount, 1);
            QCOMPARE(result.first()->whiteCount, 1);
        }
        QCOMPARE(state_.regionReads, 2);
        QCOMPARE(state_.captureCount, 3);
        QVERIFY(!status.isEmpty());
        QVERIFY(status.first()[1].toString().contains(QStringLiteral("timeout")));
        gateway.regionReadback().setEnabled(false);
        gateway.regionReadback().setEnabled(true);
        state_.captureStatus = -4;
        QVERIFY_THROWS_EXCEPTION(NativeException,
            static_cast<void>(gateway.captureWindowStatistics(123, {std::nullopt})));
        QCOMPARE(state_.regionReads, 3);
    }

    void scansBorrowedFramesUsingTheirStrideAndReleasesOnce()
    {
        auto functions = fakeFunctions();
        functions.captureFrame = fakeCaptureFrame;
        functions.releaseFrame = fakeReleaseFrame;
        NativeGateway gateway(functions);
        const auto results = gateway.captureWindowStatistics(123, {std::nullopt, QRect(0, 0, 2, 1)});
        QCOMPARE(state_.captureCount, 0);
        QCOMPARE(state_.frameCaptureCount, 1);
        QCOMPARE(state_.frameReleaseCount, 1);
        QCOMPARE(results[0]->pixelCount, qsizetype{48});
        QCOMPARE(results[0]->redCount, qsizetype{1});
        QCOMPARE(results[0]->whiteCount, qsizetype{1});
        QCOMPARE(results[1]->whiteCount, qsizetype{1});
    }

    void releasesBorrowedFrameOnNativeFailureAndInvalidStride()
    {
        auto functions = fakeFunctions();
        functions.captureFrame = fakeCaptureFrame;
        functions.releaseFrame = fakeReleaseFrame;
        NativeGateway gateway(functions);
        state_.captureStatus = -4;
        QVERIFY_EXCEPTION_THROWN(
            static_cast<void>(gateway.captureWindowStatistics(123, {std::nullopt})), NativeException);
        QCOMPARE(state_.frameReleaseCount, 1);
        state_.captureStatus = 0;
        state_.frameStride = 16;
        QVERIFY_EXCEPTION_THROWN(
            static_cast<void>(gateway.captureWindowStatistics(123, {std::nullopt})), NativeException);
        QCOMPARE(state_.frameReleaseCount, 2);
    }

private:
    FakeState state_{};
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().value(1) == QStringLiteral("--capture-worker")) {
        return runCaptureWorker([](std::uintptr_t hwnd, const auto& regions) {
            if (hwnd == 123) { QThread::sleep(60); }
            RegionFrame frame;
            frame.borderStatus = QString::number(QCoreApplication::applicationPid());
            const bool gated = hwnd >= 0x10000;
            if (gated) {
                static QSemaphore stalledInThisChild;
                const auto read = static_cast<GatedRead>(hwnd & 0xffff);
                CaptureGate gate(hwnd);
                if (read == GatedRead::Stuck) { stalledInThisChild.release(); }
                SetEvent(gate.entered.get());
                if (read == GatedRead::Survivor && !stalledInThisChild.tryAcquire()) {
                    frame.error = QStringLiteral("Requests did not overlap in the same child");
                    return frame;
                }
                if (WaitForSingleObject(gate.resume.get(), 10000) != WAIT_OBJECT_0) {
                    frame.error = QStringLiteral("Test gate was never released");
                    return frame;
                }
            }
            frame.clientSize = hwnd == 789 ? QSize(640, 480) : QSize(8, 6);
            const QRect bounds(QPoint{}, frame.clientSize);
            for (const auto& region : regions) {
                QImage tile(region.value_or(bounds).intersected(bounds).size(), QImage::Format_ARGB32);
                if (!tile.isNull()) { tile.fill(gated ? Qt::red : Qt::white); }
                frame.tiles.append(tile);
            }
            return frame;
        });
    }
    NativeGatewayTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "native_gateway_test.moc"
