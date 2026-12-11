#include "config/config_schema.h"
#include "config/config_transaction.h"
#include "config/config_types.h"
#include "config/json_config_store.h"
#include "config/json_document_io.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

using namespace ConfigDocumentIO;

namespace
{
const auto journalName = QStringLiteral(".config-transaction.json");
const auto rules = QStringLiteral("colorRules.json");
const auto replicas = QStringLiteral("replicas.json");

QByteArray contents(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QString digest(const QJsonObject& object)
{
    return QString::fromLatin1(QCryptographicHash::hash(
        QJsonDocument(object).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}

// Model an interruption immediately after publishing the journal. The Windows
// test below also exercises a real replacement failure with the production writer.
QJsonObject entry(const QJsonObject& next, const QJsonObject& previous = {})
{
    return {{QStringLiteral("previousSha256"), digest(previous)}, {QStringLiteral("next"), next}};
}

QJsonObject journal(const QJsonObject& sections)
{
    return {{QStringLiteral("format"), 1}, {QStringLiteral("sections"), sections},
            {QStringLiteral("sha256"), digest(sections)}};
}
} // namespace

class ConfigTransactionTest final : public QObject
{
    Q_OBJECT

private slots:
#ifdef Q_OS_WIN
    void readOnlySnapshotRejectsConcurrentChangesAndPendingRecovery()
    {
        QTemporaryDir dir;
        QString error;
        ConfigTransaction reader(dir.path());
        QVERIFY2(reader.beginReadOnly(&error), qPrintable(error));
        QVERIFY(reader.verifyRead(&error));
        QVERIFY(!reader.commit({}, &error));
        QVERIFY(writeJsonObjectAtomically(dir.filePath(rules), {}, &error));
        QTRY_VERIFY(!reader.verifyRead(&error));
        QVERIFY(writeJsonObjectAtomically(dir.filePath(journalName), {}, &error));
        ConfigTransaction pending(dir.path());
        QVERIFY(!pending.beginReadOnly(&error));
        QVERIFY(QFile::exists(dir.filePath(journalName)));
    }
#endif

    void emptyAndSuccessfulTransactionsLeaveNoMetadata()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("cache"));
        JsonConfigStore store(path);
        AppConfig config;
        QString error;
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QVERIFY(!QFileInfo::exists(path));
        QVERIFY2(store.save(config, &error), qPrintable(error));
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QVERIFY2(store.save(config, &error), qPrintable(error));
        const auto files = QDir(path).entryList(QDir::Files | QDir::Hidden);
        QVERIFY(files.contains(rules));
        QVERIFY(!files.contains(journalName));
        QVERIFY(!files.contains(QStringLiteral(".config.lock")));
    }

    void directoryLockCoversTheWholeOperation()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        JsonConfigStore store(dir.path());
        QString error;
        {
            ConfigTransaction reading(dir.path());
            QVERIFY2(reading.begin(&error), qPrintable(error));
            QVERIFY(!store.save(AppConfig{}, &error));
            QVERIFY(!error.isEmpty());
            QVERIFY(!QFileInfo::exists(dir.filePath(rules)));
        }
        QVERIFY2(store.save(AppConfig{}, &error), qPrintable(error));
    }

    void loadRecoversMissingAndEmptyTargets()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QString error;
        QVERIFY(writeJsonObjectAtomically(dir.filePath(rules), {}, &error));
        const auto pending = journal({
            {rules, entry({{QStringLiteral("nextColorRuleNumber"), 42}})},
            {replicas, entry({{QStringLiteral("lockReplicaSize"), true}})},
        });
        QVERIFY(writeJsonObjectAtomically(dir.filePath(journalName), pending, &error));
        JsonConfigStore store(dir.path());
        AppConfig loaded;
        QVERIFY2(store.load(loaded, &error), qPrintable(error));
        QCOMPARE(loaded.nextColorRuleNumber, 42);
        QVERIFY(loaded.lockReplicaSize);
        QVERIFY(!QFileInfo::exists(dir.filePath(journalName)));
    }

    void saveComparesAgainstRecoveredFiles()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        JsonConfigStore store(dir.path());
        QString error;
        QVERIFY2(store.save(AppConfig{}, &error), qPrintable(error));
        QJsonObject original;
        QVERIFY(readJsonObject(dir.filePath(rules), &original, &error));
        auto next = original;
        next.insert(QStringLiteral("nextColorRuleNumber"), 42);
        const auto pending = journal({{rules, entry(next, original)}});
        QVERIFY(writeJsonObjectAtomically(dir.filePath(journalName), pending, &error));
        QVERIFY2(store.save(AppConfig{}, &error), qPrintable(error));
        QVERIFY(!QFileInfo::exists(dir.filePath(journalName)));
        AppConfig loaded;
        QVERIFY2(store.load(loaded, &error), qPrintable(error));
        QCOMPARE(loaded.nextColorRuleNumber, 1);
    }

#ifdef Q_OS_WIN
    void failedSecondReplacementBlocksMixedReadsAndResumesExactlyOnce()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        JsonConfigStore store(dir.path());
        AppConfig config;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        const auto first = dir.filePath(rules);
        const auto second = dir.filePath(replicas);
        const auto beforeFirst = contents(first);
        const auto beforeSecond = contents(second);
        const auto log = dir.filePath(journalName);
        config.nextColorRuleNumber = 42;
        config.lockReplicaSize = true;
        {
            // Permit validation reads but deny the second atomic rename.
            const auto handle = CreateFileW(QDir::toNativeSeparators(second).toStdWString().c_str(),
                                            GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            QVERIFY(handle != INVALID_HANDLE_VALUE);
            const auto close = qScopeGuard([handle] { CloseHandle(handle); });
            QVERIFY(!store.save(config, &error));
            QVERIFY(!error.isEmpty());
            QVERIFY(contents(first) != beforeFirst);
            QCOMPARE(contents(second), beforeSecond);
            const auto published = contents(log);
            QVERIFY(!published.isEmpty());
            AppConfig untouched;
            untouched.nextColorRuleNumber = 99;
            QVERIFY(!store.load(untouched, &error));
            QCOMPARE(untouched.nextColorRuleNumber, 99);
            QVERIFY(!store.save(AppConfig{}, &error));
            QCOMPARE(contents(log), published);
        }
        QFile applied(first);
        QVERIFY(applied.open(QIODevice::ReadWrite));
        QVERIFY(applied.setFileTime(QDateTime(QDate(2000, 1, 1), QTime(0, 0)),
                                    QFileDevice::FileModificationTime));
        applied.close();
        const auto appliedAt = QFileInfo(first).lastModified();
        AppConfig loaded;
        QVERIFY2(store.load(loaded, &error), qPrintable(error));
        QCOMPARE(loaded.nextColorRuleNumber, 42);
        QVERIFY(loaded.lockReplicaSize);
        QCOMPARE(QFileInfo(first).lastModified(), appliedAt);
        QVERIFY(!QFileInfo::exists(log));
        QVERIFY2(store.load(loaded, &error), qPrintable(error));
        QCOMPARE(QFileInfo(first).lastModified(), appliedAt);
    }
#endif

    void invalidRecoveryLeavesAllFilesIntact_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QJsonObject>("disk");
        QTest::addColumn<QJsonObject>("next");
        QTest::addColumn<QString>("damage");
        const QJsonObject empty;
        const QJsonObject future{{QStringLiteral("schemaVersion"), currentSchemaVersion + 1}};
        const QJsonObject malformed{{QStringLiteral("schemaVersion"), currentSchemaVersion},
                                    {QStringLiteral("replicas"), QJsonArray{false}}};
        const QJsonObject next{{QStringLiteral("lockReplicaSize"), true}};
        QTest::newRow("truncated") << replicas << empty << next << QStringLiteral("truncate");
        QTest::newRow("checksum") << replicas << empty << next << QStringLiteral("checksum");
        QTest::newRow("format") << replicas << empty << next << QStringLiteral("format");
        QTest::newRow("bad-entry") << replicas << empty << next << QStringLiteral("entry");
        QTest::newRow("unknown-file") << QStringLiteral("other.json") << empty << next << QString{};
        QTest::newRow("parent") << QStringLiteral("../outside.json") << empty << next << QString{};
        QTest::newRow("windows-parent") << QStringLiteral("..\\outside.json") << empty << next << QString{};
        QTest::newRow("alternate-stream") << QStringLiteral("replicas.json:data") << empty << next << QString{};
        QTest::newRow("future-journal-section") << replicas << empty << future << QString{};
        QTest::newRow("future-disk-section") << replicas << future << next << QString{};
        QTest::newRow("malformed-journal-section") << replicas << empty << malformed << QStringLiteral("schema");
        QTest::newRow("malformed-disk-section") << replicas << malformed << next << QStringLiteral("schema");
        QTest::newRow("external-edit") << replicas << QJsonObject{{QStringLiteral("manual"), true}}
                                       << next << QString{};
    }

    void invalidRecoveryLeavesAllFilesIntact()
    {
        QFETCH(QString, name);
        QFETCH(QJsonObject, disk);
        QFETCH(QJsonObject, next);
        QFETCH(QString, damage);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QDir cache(dir.filePath(QStringLiteral("cache")));
        QVERIFY(cache.mkpath(QStringLiteral(".")));
        const auto outside = dir.filePath(QStringLiteral("outside.json"));
        const auto target = cache.filePath(replicas);
        const auto log = cache.filePath(journalName);
        QString error;
        QVERIFY(writeJsonObjectAtomically(outside, {}, &error));
        QVERIFY(writeJsonObjectAtomically(target, disk, &error));
        // Match the previous digest even for malformed sections so a conflict
        // cannot mask a missing schema check.
        auto second = entry(next, damage == QStringLiteral("schema") ? disk : QJsonObject{});
        if (damage == QStringLiteral("entry")) {
            second.remove(QStringLiteral("next"));
        }
        auto document = journal({
            {rules, entry({{QStringLiteral("nextColorRuleNumber"), 42}})}, {name, second},
        });
        if (damage == QStringLiteral("checksum")) {
            document.insert(QStringLiteral("sha256"), QStringLiteral("wrong"));
        } else if (damage == QStringLiteral("format")) {
            document.insert(QStringLiteral("format"), 99);
        }
        QVERIFY(writeJsonObjectAtomically(log, document, &error));
        if (damage == QStringLiteral("truncate")) {
            QVERIFY(QFile::resize(log, 12));
        }
        const auto originalLog = contents(log);
        const auto originalTarget = contents(target);
        const auto originalOutside = contents(outside);
        JsonConfigStore store(cache.path());
        AppConfig loaded;
        loaded.nextColorRuleNumber = 99;
        QVERIFY(!store.load(loaded, &error));
        QVERIFY(!error.isEmpty());
        if (damage == QStringLiteral("schema")) {
            QVERIFY2(error.contains(replicas) && error.contains(QStringLiteral("replicas[0]")), qPrintable(error));
        }
        QCOMPARE(loaded.nextColorRuleNumber, 99);
        QVERIFY(!store.save(AppConfig{}, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(contents(log), originalLog);
        QCOMPARE(contents(target), originalTarget);
        QCOMPARE(contents(outside), originalOutside);
        QVERIFY(!QFileInfo::exists(cache.filePath(rules)));
    }
};

QTEST_GUILESS_MAIN(ConfigTransactionTest)

#include "config_transaction_test.moc"
