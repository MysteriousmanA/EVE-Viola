// Desktop-only check. Use a covered, changing test window, never a game window.
#include "platform/native_gateway.h"
#include "platform/capture_worker.h"
#include <QAbstractEventDispatcher>
#include <QEventLoop>
#include <QTimer>
#include <QApplication>
#include <QElapsedTimer>
#include <QPainter>
#include <QTest>
#include <QTextStream>
#include <QWidget>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <numeric>

class Pattern final : public QWidget {
public:
    bool red = true;
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::white);
        painter.fillRect(0, 0, 48, 48, red ? Qt::red : Qt::white);
        painter.fillRect(width() - 48, height() - 48, 48, 48, Qt::red);
    }
};

int main(int argc, char** argv)
{
    if (argc == 2 && QByteArrayView(argv[1]) == "--capture-worker") {
        QCoreApplication worker(argc, argv);
        return runCaptureWorker();
    }
    QApplication app(argc, argv);
    QTextStream out(stdout);
    Pattern window;
    window.setWindowTitle(QStringLiteral("EVE-Viola capture test"));
    window.resize(640, 400);
    window.show();
    if (!QTest::qWaitForWindowExposed(&window)) { return 2; }
    QWidget cover;
    cover.setWindowTitle(QStringLiteral("EVE-Viola occlusion test"));
    cover.setGeometry(window.frameGeometry().adjusted(-10, -10, 10, 10));
    cover.show();
    cover.raise();
    if (!QTest::qWaitForWindowExposed(&cover)) { return 2; }
    auto functions = NativeFunctions::linked();
    functions.isolateStatistics = true;
    NativeGateway gateway(functions);
    QString status;
    QObject::connect(&gateway.regionReadback(), &RegionReadback::statusChanged, &app,
        [&](quint64, const QString& message) { status = message; });
    const auto hwnd = static_cast<std::uintptr_t>(window.winId());
    QThreadPool worker;
    worker.setMaxThreadCount(1);
    for (bool wgc : {false, true}) {
        gateway.regionReadback().setEnabled(wgc);
        QList<double> times;
        for (int i = 0; i <= 20; ++i) {
            window.red = (i % 2 == 0);
            window.resize(i < 10 ? 640 : 600, 400);
            window.repaint();
            QTest::qWait(70);
            const QSize size = window.size() * window.devicePixelRatioF();
            const int boundary = qRound(48 * window.devicePixelRatioF());
            auto future = QtConcurrent::run(&worker, [&, size, boundary] {
                QElapsedTimer timer;
                timer.start();
                auto batch = gateway.statisticsCaptureFunction()(hwnd, {
                    {QRect(0, 0, 10, 10), {}},
                    {QRect(size.width() - 10, size.height() - 30, 30, 10), {}},
                    {QRect(100, 100, 30, 30), {}},
                    {QRect(boundary - 5, boundary - 5, 10, 10), {}}
                });
                return std::make_pair(batch, timer.nsecsElapsed() / 1e6);
            });
            while (!future.isFinished()) { QTest::qWait(2); }
            QCoreApplication::processEvents();
            const auto [batch, elapsed] = future.result();
            if ((wgc && !status.contains(QStringLiteral("使用 WGC"))) || batch.frameSize != size
                || batch.results.size() != 4 || !batch.results[0] || !batch.results[1] || !batch.results[2]
                || !batch.results[3] || batch.results[3]->redCount != (window.red ? 25 : 0)
                || batch.results[0]->redCount != (window.red ? 100 : 0)
                || batch.results[1]->redCount != 100 || batch.results[1]->pixelCount != 100
                || batch.results[2]->whiteCount != 900) {
                out << "FAIL wgc=" << wgc << " iteration=" << i << " " << status << Qt::endl;
                for (const auto& result : batch.results) {
                    if (result) { out << result->pixelCount << " red=" << result->redCount
                                      << " white=" << result->whiteCount << Qt::endl; }
                }
                return 1;
            }
            if (i) { times.append(elapsed); }
        }
        std::sort(times.begin(), times.end());
        if (wgc) { out << "Capture status: " << status << Qt::endl; }
        out << (wgc ? "WGC" : "Original") << " 20/20 mean_ms="
            << std::accumulate(times.begin(), times.end(), 0.0) / times.size()
            << " p95_ms=" << times[18] << Qt::endl;
        QTest::qWait(200);
        int wakes = 0;
        QEventLoop idle;
        QObject::connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::awake,
                         &idle, [&] { ++wakes; });
        QTimer::singleShot(2000, &idle, &QEventLoop::quit);
        idle.exec();
        out << "Idle UI event loop wakes in 2 s (including timer): " << wakes << Qt::endl;
    }
    const QSize size = window.size() * window.devicePixelRatioF();
    auto corner = QtConcurrent::run(&worker, [&] {
        return gateway.captureWindowStatistics(hwnd, {QRect(size.width() - 10, size.height() - 10, 10, 10)});
    });
    while (!corner.isFinished()) { QTest::qWait(2); }
    QCoreApplication::processEvents();
    out << "Corner: " << status << Qt::endl;
    if (!corner.result().first() || corner.result().first()->redCount != 100) { return 1; }
    for (int i = 0; i < 3; ++i) {
        gateway.regionReadback().setEnabled(false);
        gateway.regionReadback().setEnabled(true);
        status.clear();
        auto again = QtConcurrent::run(&worker, [&] {
            return gateway.captureWindowStatistics(hwnd, {QRect(0, 0, 10, 10)});
        });
        while (!again.isFinished()) { QTest::qWait(2); }
        QCoreApplication::processEvents();
        if (!status.contains(QStringLiteral("使用 WGC")) || !again.result().first()
            || again.result().first()->redCount != 100) { return 1; }
    }
    // Keep WGC active beyond the fallback thread's idle expiry. This also
    // provides a stable interval for observing the child release its GDI bitmap.
    out << "Checking sustained WGC after fallback" << Qt::endl;
    for (int i = 0; i < 12; ++i) {
        QTest::qWait(1000);
        auto sample = QtConcurrent::run(&worker, [&] {
            return gateway.captureWindowStatistics(hwnd, {QRect(0, 0, 10, 10)});
        });
        while (!sample.isFinished()) { QTest::qWait(2); }
        QCoreApplication::processEvents();
        const auto result = sample.result();
        if (!status.contains(QStringLiteral("使用 WGC")) || result.size() != 1
            || !result.first() || result.first()->redCount != 100) { return 1; }
    }
    window.showMinimized();
    QTest::qWait(150);
    const auto minimized = createGraphicsCaptureReader()(hwnd, {QRect(0, 0, 10, 10)});
    if (minimized.error.isEmpty()) { return 1; }
    out << "Minimized source requests fallback." << Qt::endl;
    return 0;
}
