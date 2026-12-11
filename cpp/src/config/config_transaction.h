#pragma once

#include <QJsonObject>
#include <QLockFile>
#include <QMap>
#include <QString>

namespace ConfigDocumentIO
{
struct SectionChange {
    QJsonObject previous;
    QJsonObject next;
};

// Keep this object alive across the entire load or save, including validation.
// A failed commit may have published the journal. Only a fresh begin may resume it.
class ConfigTransaction final
{
public:
    explicit ConfigTransaction(const QString& directory);
    ~ConfigTransaction();
    [[nodiscard]] bool begin(QString* error);
    [[nodiscard]] bool beginRead(QString* error);
    [[nodiscard]] bool verifyRead(QString* error) const;
#ifdef Q_OS_WIN
    [[nodiscard]] bool beginReadOnly(QString* error);
#endif
    [[nodiscard]] bool commit(const QMap<QString, SectionChange>& changes, QString* error);

private:
    QString directory_;
    QLockFile lock_;
    bool ready_ = false;
#ifdef Q_OS_WIN
    void* changeNotification_ = nullptr;
#endif
};
} // namespace ConfigDocumentIO
