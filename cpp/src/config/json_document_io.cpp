#include "config/json_document_io.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>

namespace ConfigDocumentIO
{
bool fail(QString* error, const QString& message)
{
    if (error != nullptr) {
        *error = message;
    }
    return false;
}

QString sectionFilePath(const QString& directory, const QString& name)
{
    return QDir(directory).filePath(name);
}

bool readJsonObject(const QString& path, QJsonObject* object, QString* error)
{
    QFile file(path);
    if (!file.exists()) {
        *object = {};
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(error, QStringLiteral("无法读取配置文件 %1，%2").arg(path, file.errorString()));
    }
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        return fail(error, QStringLiteral("读取配置文件失败 %1，%2").arg(path, file.errorString()));
    }
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return fail(error, QStringLiteral("配置文件 %1 的 JSON 无效，位置 %2，%3")
                               .arg(path).arg(parseError.offset).arg(parseError.errorString()));
    }
    if (!document.isObject()) {
        return fail(error, QStringLiteral("配置文件 %1 的根节点必须是 JSON 对象").arg(path));
    }
    *object = document.object();
    return true;
}

bool writeJsonObjectAtomically(const QString& path, const QJsonObject& object, QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return fail(error, QStringLiteral("无法写入配置文件 %1，%2").arg(path, file.errorString()));
    }
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size()) {
        return fail(error, QStringLiteral("写入配置文件失败 %1，%2").arg(path, file.errorString()));
    }
    if (!file.commit()) {
        return fail(error, QStringLiteral("保存配置文件失败 %1，%2").arg(path, file.errorString()));
    }
    return true;
}
} // namespace ConfigDocumentIO
