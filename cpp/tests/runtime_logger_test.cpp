#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QSemaphore>
#include <QTemporaryDir>
#include <thread>
#include <utility>
#include <vector>

#include "runtime/runtime_logger.h"
#include "runtime/window_activation_diagnostics.h"

class RuntimeLoggerTest final : public QObject {
    Q_OBJECT

    static QList<QByteArray> lines(const QString& directory)
    {
        QList<QByteArray> result;
        for (const auto& name : QDir(directory).entryList({QStringLiteral("*.jsonl")}, QDir::Files)) {
            QFile file(QDir(directory).filePath(name));
            if (file.open(QIODevice::ReadOnly)) {
                for (const auto& line : file.readAll().split('\n')) {
                    if (!line.isEmpty()) { result.append(line); }
                }
            }
        }
        return result;
    }

private slots:
    void cleanup()
    {
        RuntimeLogger::initialize({});
    }

    void smallBatchStaysInMemoryUntilFlush()
    {
        QTemporaryDir directory;
        const auto close = qScopeGuard([] { RuntimeLogger::initialize({}); });
        RuntimeLogger::initialize(directory.path());
        const auto id = RuntimeLogger::writeEvent(QStringLiteral("test"), {{QStringLiteral("value"), 42}});
        QVERIFY(lines(directory.path()).isEmpty());
        QVERIFY(RuntimeLogger::flush());
        const auto saved = lines(directory.path());
        QCOMPARE(saved.size(), 1);
        const auto event = QJsonDocument::fromJson(saved.first()).object();
        QCOMPARE(event.value(QStringLiteral("event_id")).toString(), id);
        QCOMPARE(event.value(QStringLiteral("value")).toInt(), 42);
        QVERIFY(RuntimeLogger::flush());
        QCOMPARE(lines(directory.path()).size(), 1);
    }

    void automaticActivationRetainsWindowDiagnostics()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto close = qScopeGuard([] { RuntimeLogger::initialize({}); });
        RuntimeLogger::initialize(directory.path());
        const std::uintptr_t observedForeground = 0x456;
        QSemaphore reported;
        auto diagnostics = windowActivationDiagnostics();
        diagnostics.writeOutcome = [writeOutcome = std::move(diagnostics.writeOutcome), &reported](
            const ActivationCoordinator::Outcome& outcome, const QJsonObject& before) {
            writeOutcome(outcome, before);
            reported.release();
        };
        ActivationCoordinator coordinator([observedForeground](std::uintptr_t) {
            return observedForeground;
        }, {}, std::move(diagnostics));
        coordinator.queueAutomaticActivation(7, 0x123, 0,
            QStringLiteral("test-trigger"), QStringLiteral("小窗 #7"), QStringLiteral("EVE - Test"));
        coordinator.flushAutomaticActivationsAsync();
        QVERIFY(reported.tryAcquire(1, 5000));

        QVERIFY(RuntimeLogger::flush());
        const auto saved = lines(directory.path());
        QCOMPARE(saved.size(), 1);
        const auto event = QJsonDocument::fromJson(saved.first()).object();
        QCOMPARE(event.value(QStringLiteral("event")).toString(), QStringLiteral("window_activation"));
        QCOMPARE(event.value(QStringLiteral("origin")).toString(), QStringLiteral("color_logic"));
        QCOMPARE(event.value(QStringLiteral("trigger_event_id")).toString(), QStringLiteral("test-trigger"));
        QCOMPARE(event.value(QStringLiteral("replica_id")).toInt(), 7);
        QCOMPARE(event.value(QStringLiteral("target_hwnd")).toString(), RuntimeLogger::formatWindowHandle(0x123));
        QCOMPARE(event.value(QStringLiteral("result")).toString(), QStringLiteral("success"));
        QVERIFY(event.value(QStringLiteral("activation_check_foreground_available")).toBool());
#ifdef Q_OS_WIN
        QVERIFY(event.contains(QStringLiteral("before_foreground_hwnd")));
        QVERIFY(event.contains(QStringLiteral("after_z_order_first_visible_hwnd")));
        QCOMPARE(event.value(QStringLiteral("activation_check_foreground_hwnd")).toString(),
            RuntimeLogger::formatWindowHandle(observedForeground));
#endif
    }

    void thresholdAndConcurrentEventsPreserveEveryLine()
    {
        QTemporaryDir directory;
        const auto close = qScopeGuard([] { RuntimeLogger::initialize({}); });
        RuntimeLogger::initialize(directory.path());
        std::vector<std::thread> writers;
        for (int thread = 0; thread < 4; ++thread) {
            writers.emplace_back([thread] {
                for (int sequence = 0; sequence < 200; ++sequence) {
                    RuntimeLogger::writeEvent(QStringLiteral("concurrent"), {
                        {QStringLiteral("writer"), thread},
                        {QStringLiteral("sequence"), sequence},
                        {QStringLiteral("payload"), QString(200, QLatin1Char('x'))}});
                }
            });
        }
        for (auto& writer : writers) { writer.join(); }
        QVERIFY(!lines(directory.path()).isEmpty());
        QVERIFY(RuntimeLogger::flush());
        const auto saved = lines(directory.path());
        QCOMPARE(saved.size(), 800);
        QSet<QString> ids;
        QSet<QString> events;
        for (const auto& line : saved) {
            QJsonParseError error;
            const auto document = QJsonDocument::fromJson(line, &error);
            QCOMPARE(error.error, QJsonParseError::NoError);
            const auto event = document.object();
            ids.insert(event.value(QStringLiteral("event_id")).toString());
            events.insert(QStringLiteral("%1:%2")
                .arg(event.value(QStringLiteral("writer")).toInt())
                .arg(event.value(QStringLiteral("sequence")).toInt()));
        }
        QCOMPARE(ids.size(), 800);
        QCOMPARE(events.size(), 800);
    }

    void reinitializeFlushesPreviousDirectory()
    {
        QTemporaryDir first;
        QTemporaryDir second;
        const auto close = qScopeGuard([] { RuntimeLogger::initialize({}); });
        RuntimeLogger::initialize(first.path());
        RuntimeLogger::writeEvent(QStringLiteral("first"));
        RuntimeLogger::initialize(second.path());
        QCOMPARE(lines(first.path()).size(), 1);
        RuntimeLogger::writeEvent(QStringLiteral("second"));
        QVERIFY(RuntimeLogger::flush());
        QCOMPARE(lines(second.path()).size(), 1);
    }

    void failedDestinationCanRecoverWithoutLosingPendingEvents()
    {
        QTemporaryDir directory;
        const auto close = qScopeGuard([] { RuntimeLogger::initialize({}); });
        const auto destination = directory.filePath(QStringLiteral("blocked"));
        QFile blocker(destination);
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        RuntimeLogger::initialize(destination);
        RuntimeLogger::writeEvent(QStringLiteral("retry"));
        QVERIFY(!RuntimeLogger::flush());
        QVERIFY(blocker.remove());
        QVERIFY(RuntimeLogger::flush());
        QCOMPARE(lines(destination).size(), 1);
    }
};

QTEST_GUILESS_MAIN(RuntimeLoggerTest)
#include "runtime_logger_test.moc"
