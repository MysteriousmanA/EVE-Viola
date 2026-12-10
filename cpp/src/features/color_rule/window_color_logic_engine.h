#pragma once
#include <optional>
#include <QHash>
#include <QSet>
#include "config/config_types.h"
#include "features/color_rule/compiled_color_condition.h"

struct WindowLogicTrigger {
    ColorRule rule;
    quint64 token{};
};

struct WindowLogicCompletion {
    bool clearFlash{};
    bool syncSampling{};
};

// All timestamps are caller-supplied monotonic milliseconds.
class WindowColorLogicEngine final {
public:
    void configure(const QList<ColorRule>& rules, bool preserveUnchanged = false);
    QList<WindowLogicTrigger> observe(const QString& replicaId, const PixelStatistics& statistics,
        qint64 now, int validityMs, bool notificationOnly = false);
    void invalidate(const QString& replicaId, qint64 now);
    void expire(qint64 now);
    [[nodiscard]] std::optional<qint64> nextExpiry() const;
    void resetObservations();
    WindowLogicCompletion complete(quint64 token, bool succeeded);
    void suppress(quint64 token);
    bool toggleRules(int firstRule, int secondRule);
    [[nodiscard]] QSet<int> transitionRules(const QSet<int>& stop, const QSet<int>& start);
    bool conditionMet(int ruleNumber, qint64 now) const;
    bool ruleTriggered(int ruleNumber, qint64 now) const;
    bool ruleActive(int ruleNumber) const;
    bool pending(const WindowLogicTrigger& trigger) const;
    [[nodiscard]] bool watches(const QString& replicaId) const { return inputs_.contains(replicaId); }
    QList<PixelColorTarget> requiredColors(const QString& replicaId) const;
    QList<PixelColorTarget> activeColors(const QString& replicaId) const;
    int triggerCount(int ruleNumber) const;
private:
    struct Sample { PixelStatistics statistics; qint64 expiresAt{}; };
    struct WindowCondition {
        QString replicaId;
        std::optional<CompiledColorCondition> condition;
    };
    // A continuous match may have been rate-limited, or its feedback may
    // already have finished. Only an actual trigger qualifies a shortcut.
    // Jumping to a rule with pending feedback rearms its edge. That feedback
    // can still finish, but cannot advance the rule without a fresh match.
    enum class Match { None, Matched, Triggered, Rearmed };
    struct State {
        ColorRule rule;
        bool active{};
        Match match{};
        bool replay{};
        quint64 pending{};
        int count{};
        QList<WindowCondition> conditions;
        QList<qint64> recentTriggers;

        bool tryRecordTrigger(qint64 now);
        void setActive(bool enabled);
    };
    bool conditionMet(const State& state, qint64 now) const;
    void refreshConditions(qint64 now);
    QList<State> states_;
    QHash<int, qsizetype> stateIndexes_;
    struct Input {
        QList<qsizetype> rules;
        QList<PixelColorTarget> colors;
    };
    QHash<QString, Input> inputs_;
    QHash<QString, Sample> samples_;
    quint64 nextToken_{}; // Never reset: stale feedback cannot complete a new trigger.
};
