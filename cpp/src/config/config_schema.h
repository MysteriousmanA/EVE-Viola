#pragma once

#include "config/json_document_io.h"
#include <QJsonArray>
#include <QSet>

namespace ConfigDocumentIO {

inline constexpr int currentSchemaVersion = 2;

inline bool validateSchema(const QJsonObject& object, const QString& name, QString* error)
{
    const auto version = object.value(QStringLiteral("schemaVersion"));
    // Files predating explicit schema versions use the original layout.
    if (version.isUndefined() || version.toInt() == 1) { return true; }
    if (version.toInt() != currentSchemaVersion) {
        return fail(error, QStringLiteral("配置文件版本无效或当前程序不支持：%1。请检查文件或使用兼容版本。").arg(name));
    }
    // Only legacy documents may synthesize identities from display names.
    const auto presets = object.value(QStringLiteral("regionPresets"));
    if (presets.isUndefined()) { return true; }
    if (!presets.isArray()) {
        return fail(error, QStringLiteral("区域预设列表格式无效：%1").arg(name));
    }
    QSet<QString> ids;
    for (const auto& value : presets.toArray()) {
        const auto id = value.toObject().value(QStringLiteral("id")).toString();
        if (id.isEmpty() || id != id.trimmed() || ids.contains(id)) {
            return fail(error, QStringLiteral("区域预设标识为空、格式无效或重复：%1").arg(name));
        }
        ids.insert(id);
    }
    return true;
}

} // namespace ConfigDocumentIO
