#include "features/color_rule/account_trigger_history.h"

#include <utility>

#include "config/config_types.h"

void AccountTriggerHistory::record(const ColorRule& rule, quintptr hwnd, qint64 detectedAt)
{
    recent_.insert(rule.number, {rule.targetReplicaId, hwnd, detectedAt + kRetentionMs});
}

void AccountTriggerHistory::remove(int ruleNumber)
{
    recent_.remove(ruleNumber);
}

void AccountTriggerHistory::clearRecords()
{
    recent_.clear();
}

bool AccountTriggerHistory::updateLabels(
    const QList<ColorRule>& rules, qint64 now, const SourceLookup& sourceForReplica)
{
    if (recent_.isEmpty() && labels_.isEmpty()) {
        return false;
    }
    for (auto it = recent_.begin(); it != recent_.end();) {
        if (now >= it->expiresAt || sourceForReplica(it->targetReplicaId) != it->hwnd) {
            it = recent_.erase(it);
        } else {
            ++it;
        }
    }
    if (recent_.isEmpty()) {
        const bool changed = !labels_.isEmpty();
        labels_.clear();
        return changed;
    }

    QHash<quintptr, QStringList> labels;
    for (const auto& rule : rules) {
        const auto trigger = recent_.constFind(rule.number);
        if (trigger == recent_.cend()) {
            continue;
        }
        const int number = rule.definitionNumber > 0 ? rule.definitionNumber : rule.number;
        const QString note = rule.note.trimmed();
        const QString label = note.isEmpty()
            ? QStringLiteral("逻辑 #%1").arg(number)
            : QStringLiteral("#%1 %2").arg(number).arg(note);
        auto& accountLabels = labels[trigger->hwnd];
        if (!accountLabels.contains(label)) {
            accountLabels.append(label);
        }
    }
    if (labels == labels_) {
        return false;
    }
    labels_ = std::move(labels);
    return true;
}

std::optional<qint64> AccountTriggerHistory::nextExpiry() const
{
    std::optional<qint64> next;
    for (const auto& trigger : recent_) {
        if (!next || trigger.expiresAt < *next) {
            next = trigger.expiresAt;
        }
    }
    return next;
}
