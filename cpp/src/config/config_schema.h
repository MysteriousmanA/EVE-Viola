#pragma once

#include <QJsonObject>

namespace ConfigDocumentIO {

inline constexpr int currentSchemaVersion = 2;

// Accept either a section filename (journal) or its full path (on disk).
[[nodiscard]] bool validateSchema(const QJsonObject& object, const QString& name, QString* error);

} // namespace ConfigDocumentIO
