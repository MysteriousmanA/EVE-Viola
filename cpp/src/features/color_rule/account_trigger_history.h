#pragma once

#include <functional>
#include <optional>

#include <QHash>
#include <QList>
#include <QStringList>

struct ColorRule;

class AccountTriggerHistory final {
public:
    using SourceLookup = std::function<std::optional<quintptr>(const QString& replicaId)>;
    static constexpr qint64 kRetentionMs = 10000;

    // All times are monotonic milliseconds supplied by the caller.
    void record(const ColorRule& rule, quintptr hwnd, qint64 detectedAt);
    void remove(int ruleNumber);
    void clearRecords();
    // Returns whether the labels changed since the last update.
    [[nodiscard]] bool updateLabels(const QList<ColorRule>& rules, qint64 now, const SourceLookup& sourceForReplica);
    [[nodiscard]] const QHash<quintptr, QStringList>& labels() const noexcept { return labels_; }
    [[nodiscard]] std::optional<qint64> nextExpiry() const;

private:
    struct Trigger {
        QString targetReplicaId;
        quintptr hwnd;
        qint64 expiresAt;
    };

    QHash<int, Trigger> recent_;
    QHash<quintptr, QStringList> labels_;
};
