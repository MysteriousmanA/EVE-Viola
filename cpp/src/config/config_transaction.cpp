#include "config/config_transaction.h"

#include "config/config_schema.h"
#include "config/config_types.h"
#include "config/json_document_io.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QStringList>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace ConfigDocumentIO
{
namespace
{
const auto journalName = QStringLiteral(".config-transaction.json");
const auto lockName = QStringLiteral(".config.lock");

const QStringList& sectionNames()
{
    static const QStringList names = [] {
        QStringList result{QStringLiteral("regionPresets.json"), QStringLiteral("colorRules.json"),
                           QStringLiteral("pagePartition.json"), QStringLiteral("replicas.json")};
        for (int index = 1; index <= kPresetCount; ++index) {
            result.append(QStringLiteral("preset%1.json").arg(index));
        }
        return result;
    }();
    return names;
}

bool checkFile(const QString& path, QString* error)
{
    const QFileInfo info(path);
    if (info.isSymLink() || info.isJunction() || (info.exists() && !info.isFile())) {
        return fail(error, QStringLiteral("配置路径必须是普通文件 %1").arg(path));
    }
    return true;
}

QString digest(const QJsonObject& object)
{
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

bool validTarget(const QString& name, const QJsonObject& next, QString* error)
{
    if (!sectionNames().contains(name)) {
        return fail(error, QStringLiteral("配置事务包含未知文件 %1").arg(name));
    }
    return validateSchema(next, name, error);
}

// Once the journal is published, every failure leaves it in place. Replaying a
// completed replacement is harmless, including after a failed journal removal.
bool apply(const QString& directory, const QMap<QString, QJsonObject>& pending, QString* error)
{
    for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
        const auto path = sectionFilePath(directory, it.key());
        if (!checkFile(path, error) || !writeJsonObjectAtomically(path, it.value(), error)) {
            return false;
        }
    }
    QFile journal(sectionFilePath(directory, journalName));
    if (!journal.remove()) {
        return fail(error, QStringLiteral("无法移除配置事务日志 %1，%2")
                               .arg(journal.fileName(), journal.errorString()));
    }
    return true;
}

bool recover(const QString& directory, QString* error)
{
    const auto path = sectionFilePath(directory, journalName);
    if (!QFile::exists(path)) {
        return true;
    }
    QJsonObject journal;
    if (!readJsonObject(path, &journal, error)) {
        return false;
    }
    const auto sections = journal.value(QStringLiteral("sections")).toObject();
    if (journal.size() != 3 || journal.value(QStringLiteral("format")).toInt() != 1
        || sections.isEmpty() || journal.value(QStringLiteral("sha256")).toString() != digest(sections)) {
        return fail(error, QStringLiteral("配置事务日志格式或校验值无效，已保留 %1").arg(path));
    }

    // Check every target before writing the first one. An interrupted update
    // can leave a mix of old and new documents, but never a third revision.
    QMap<QString, QJsonObject> pending;
    for (auto it = sections.constBegin(); it != sections.constEnd(); ++it) {
        const auto entry = it.value().toObject();
        const auto previous = entry.value(QStringLiteral("previousSha256")).toString().toLatin1();
        const auto next = entry.value(QStringLiteral("next"));
        if (entry.size() != 2 || previous.size() != 64
            || QByteArray::fromHex(previous).toHex() != previous || !next.isObject()) {
            return fail(error, QStringLiteral("配置事务日志中的分区无效 %1").arg(it.key()));
        }
        if (!validTarget(it.key(), next.toObject(), error)) {
            return false;
        }
        pending.insert(it.key(), next.toObject());
    }
    for (const auto& name : sectionNames()) {
        const auto target = sectionFilePath(directory, name);
        if (!QFile::exists(target)) {
            continue;
        }
        QJsonObject current;
        if (!readJsonObject(target, &current, error) || !validateSchema(current, name, error)) {
            return false;
        }
        const auto it = pending.constFind(name);
        if (it == pending.cend()) {
            continue;
        }
        if (current == it.value()) {
            pending.remove(name);
        } else if (digest(current) != sections.value(name).toObject()
                                         .value(QStringLiteral("previousSha256")).toString()) {
            return fail(error, QStringLiteral("配置事务中断后文件已被修改，已保留文件和日志 %1").arg(target));
        }
    }
    return apply(directory, pending, error);
}
} // namespace

ConfigTransaction::ConfigTransaction(const QString& directory)
    : directory_(QDir(directory).absolutePath()), lock_(sectionFilePath(directory_, lockName))
{
    // A long save is still live. QLockFile can detect a dead owner independently.
    lock_.setStaleLockTime(0);
}

ConfigTransaction::~ConfigTransaction()
{
#ifdef Q_OS_WIN
    if (changeNotification_) { FindCloseChangeNotification(changeNotification_); }
#endif
}

bool ConfigTransaction::beginRead(QString* error)
{
    if (begin(error)) { return true; }
#ifdef Q_OS_WIN
    if (lock_.error() == QLockFile::PermissionError) { return beginReadOnly(error); }
#endif
    return false;
}

#ifdef Q_OS_WIN
bool ConfigTransaction::beginReadOnly(QString* error)
{
    // A read-only installation cannot create a lock. Watch before checking for
    // a writer, then reject the snapshot if a replacement raced with the read.
    if (changeNotification_ || lock_.isLocked()) { return fail(error, QStringLiteral("配置事务已开始")); }
    const auto path = QDir::toNativeSeparators(directory_);
    const auto handle = FindFirstChangeNotificationW(reinterpret_cast<LPCWSTR>(path.utf16()), FALSE,
        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);
    if (handle == INVALID_HANDLE_VALUE) {
        return fail(error, QStringLiteral("无法监视只读配置目录 %1").arg(directory_));
    }
    auto cleanup = qScopeGuard([handle] { FindCloseChangeNotification(handle); });
    if (QFile::exists(sectionFilePath(directory_, lockName))
        || QFile::exists(sectionFilePath(directory_, journalName))) {
        return fail(error, QStringLiteral("配置正在保存或需要恢复，请检查目录写入权限后重试 %1").arg(directory_));
    }
    for (const auto& name : sectionNames()) {
        if (!checkFile(sectionFilePath(directory_, name), error)) { return false; }
    }
    changeNotification_ = handle;
    cleanup.dismiss();
    if (error) { error->clear(); }
    return true;
}
#endif

bool ConfigTransaction::verifyRead(QString* error) const
{
#ifdef Q_OS_WIN
    if (changeNotification_) {
        if (WaitForSingleObject(changeNotification_, 0) == WAIT_TIMEOUT) { return true; }
        return fail(error, QStringLiteral("读取期间配置目录发生变化，请重试 %1").arg(directory_));
    }
#endif
    return ready_ || fail(error, QStringLiteral("配置读取事务未开始"));
}

bool ConfigTransaction::begin(QString* error)
{
#ifdef Q_OS_WIN
    if (changeNotification_) { return fail(error, QStringLiteral("只读事务不能切换为写入事务")); }
#endif
    if (lock_.isLocked()) {
        return fail(error, QStringLiteral("请为下一次配置操作创建新事务"));
    }
    if (!checkFile(sectionFilePath(directory_, lockName), error)) {
        return false;
    }
    if (!lock_.tryLock(1000)) {
        return fail(error, QStringLiteral("无法锁定配置目录 %1，请检查写入权限或稍后重试").arg(directory_));
    }
    if (!checkFile(sectionFilePath(directory_, journalName), error)) {
        return false;
    }
    for (const auto& name : sectionNames()) {
        if (!checkFile(sectionFilePath(directory_, name), error)) {
            return false;
        }
    }
    ready_ = recover(directory_, error);
    return ready_;
}

bool ConfigTransaction::commit(const QMap<QString, SectionChange>& changes, QString* error)
{
    if (!ready_) {
        return fail(error, QStringLiteral("配置事务尚未开始或已结束"));
    }
    ready_ = false;
    if (changes.isEmpty()) {
        return true;
    }

    QJsonObject sections;
    QMap<QString, QJsonObject> pending;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        const auto& change = it.value();
        if (!validTarget(it.key(), change.next, error)
            || !validateSchema(change.previous, it.key(), error)
            || !checkFile(sectionFilePath(directory_, it.key()), error)) {
            return false;
        }
        sections.insert(it.key(), QJsonObject{
            {QStringLiteral("previousSha256"), digest(change.previous)},
            {QStringLiteral("next"), change.next},
        });
        pending.insert(it.key(), change.next);
    }
    const QJsonObject journal{
        {QStringLiteral("format"), 1},
        {QStringLiteral("sections"), sections},
        {QStringLiteral("sha256"), digest(sections)},
    };
    const auto path = sectionFilePath(directory_, journalName);
    if (!checkFile(path, error)) {
        return false;
    }
    if (QFile::exists(path)) {
        return fail(error, QStringLiteral("已有待恢复的配置事务日志 %1").arg(path));
    }
    if (!writeJsonObjectAtomically(path, journal, error)) {
        return false;
    }
    return apply(directory_, pending, error);
}
} // namespace ConfigDocumentIO
