#include <QtTest>
#include "features/color_rule/account_trigger_history.h"
#include "features/color_rule/window_color_logic_engine.h"
#include "features/color_rule/window_color_logic_visuals.h"
#include "features/color_rule/color_rule_config.h"
#include "config/serialization/color_rules_json.h"
#include "config/serialization/replicas_json.h"

class WindowColorLogicEngineTest final : public QObject {
    Q_OBJECT
    static ColorRule jointRule() {
        ColorRule r;
        r.number = 1;
        r.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, QStringLiteral("A")},
            {QStringLiteral("白色"), QStringLiteral("<2"), -1, QStringLiteral("B")}};
        r.targetReplicaId = QStringLiteral("A");
        r.postTriggerAction = PostTriggerAction::ReverseWait;
        return r;
    }
private slots:
    void visualStatePrefersTheFirstFlashingBorder()
    {
        const auto shared = QStringLiteral("shared");
        const auto steady = QStringLiteral("steady");
        const auto secondary = QStringLiteral("secondary");
        const auto fallback = QStringLiteral("fallback");
        const auto switchOnly = QStringLiteral("switch-only");
        const auto explicitRuleTarget = QStringLiteral("explicit-rule-target");

        ColorRule inactive;
        inactive.number = 1;
        inactive.windowSwitches = {{shared, QColor(Qt::red), 0}};
        ColorRule first;
        first.number = 2;
        first.windowSwitches = {{shared, QColor(Qt::green), 0}, {steady, QColor(Qt::yellow), 0}};
        ColorRule second;
        second.number = 3;
        second.targetReplicaId = explicitRuleTarget;
        second.windowSwitches = {{shared, QColor(Qt::blue), 0}, {secondary, QColor(Qt::cyan), 0}};
        ColorRule withoutBorders;
        withoutBorders.number = 4;
        withoutBorders.targetReplicaId = fallback;
        withoutBorders.windowSwitches = {{switchOnly, QColor{}, 2}};

        const auto visuals = windowColorLogicVisuals({inactive, first, second, withoutBorders},
            {1, 3, 4}, [](int number) { return number != 1; });

        QCOMPARE(visuals.size(), 4);
        QCOMPARE(visuals.value(shared).borderColor, QColor(Qt::blue));
        QVERIFY(visuals.value(shared).flashing);
        QCOMPARE(visuals.value(steady).borderColor, QColor(Qt::yellow));
        QVERIFY(!visuals.value(steady).flashing);
        QCOMPARE(visuals.value(secondary).borderColor, QColor(Qt::cyan));
        QVERIFY(visuals.value(secondary).flashing);
        QVERIFY(!visuals.value(fallback).borderColor.isValid());
        QVERIFY(visuals.value(fallback).flashing);
        QVERIFY(!visuals.contains(switchOnly));
        QVERIFY(!visuals.contains(explicitRuleTarget));

        const auto bothTriggered = windowColorLogicVisuals({first, second},
            {2, 3}, [](int) { return true; });
        QCOMPARE(bothTriggered.value(shared).borderColor, QColor(Qt::green));
    }

    void accountTriggerLabelsStayOrderedAndExpireIndependently()
    {
        auto first = jointRule();
        first.definitionNumber = 7;
        first.note = QStringLiteral("  注意  ");
        auto duplicate = first;
        duplicate.number = 2;
        duplicate.targetReplicaId = QStringLiteral("B");
        auto fallback = jointRule();
        fallback.number = 3;
        const QList<ColorRule> rules{fallback, first, duplicate};
        QHash<QString, quintptr> sources{{QStringLiteral("A"), 123}, {QStringLiteral("B"), 123}};
        const auto sourceForReplica = [&](const QString& id) -> std::optional<quintptr> {
            const auto source = sources.constFind(id);
            return source == sources.cend() ? std::nullopt : std::optional{source.value()};
        };
        AccountTriggerHistory history;
        history.record(first, 123, 0);
        history.record(duplicate, 123, 20);
        history.record(fallback, 123, 20);

        QCOMPARE(history.nextExpiry().value_or(-1), 10000);
        QVERIFY(history.updateLabels(rules, 9999, sourceForReplica));
        QCOMPARE(history.labels().value(123),
            (QStringList{QStringLiteral("逻辑 #3"), QStringLiteral("#7 注意")}));
        // The duplicate still contributes the same label when the first event expires.
        QVERIFY(!history.updateLabels(rules, 10000, sourceForReplica));
        QCOMPARE(history.nextExpiry().value_or(-1), 10020);

        sources[QStringLiteral("B")] = 456;
        QVERIFY(history.updateLabels(rules, 10001, sourceForReplica));
        QCOMPARE(history.labels().value(123), QStringList{QStringLiteral("逻辑 #3")});
        QVERIFY(!history.labels().contains(456));
        sources[QStringLiteral("B")] = 123;
        QVERIFY(!history.updateLabels(rules, 10002, sourceForReplica));
        QVERIFY(history.updateLabels(rules, 10020, sourceForReplica));
        QVERIFY(history.labels().isEmpty());
        QVERIFY(!history.nextExpiry());
    }

    void indexesOnlyRelevantInputsAndRebuildsAfterEdits() {
        auto rule = jointRule();
        rule.windowConditions[1].replicaId = "A";
        WindowColorLogicEngine engine;
        engine.configure({rule});
        QVERIFY(engine.watches("A"));
        QVERIFY(!engine.watches("B"));
        QCOMPARE(engine.requiredColors("A").size(), 2);
        QVERIFY(engine.observe("B", {10, 2, 0}, 0, 100).isEmpty());
        QVERIFY(!engine.nextExpiry());
        QCOMPARE(engine.observe("A", {10, 2, 0}, 1, 100).size(), 1);
        for (auto& condition : rule.windowConditions) { condition.replicaId = "B"; }
        engine.configure({rule}, true);
        QVERIFY(!engine.watches("A"));
        QVERIFY(!engine.nextExpiry());
        QCOMPARE(engine.observe("B", {10, 2, 0}, 2, 100).size(), 1);
    }

    void incrementalConfigurationPreservesPendingAndJumpState() {
        auto first = jointRule(); first.postTriggerAction = PostTriggerAction::Jump; first.jumpToRule = 2;
        auto second = first; second.number = 2; second.enabled = false;
        second.postTriggerAction = PostTriggerAction::ReverseWait;
        auto unrelated = jointRule(); unrelated.number = 3;
        unrelated.windowConditions[0].replicaId = "C";
        unrelated.windowConditions[1].replicaId = "D";
        WindowColorLogicEngine engine; engine.configure({first, second});
        engine.observe("A", {10, 2, 0}, 0, 3000);
        const auto trigger = engine.observe("B", {10, 0, 0}, 1, 3000).first();
        engine.configure({unrelated, first, second}, true);
        QVERIFY(engine.pending(trigger));
        QVERIFY(engine.conditionMet(1, 2));
        QCOMPARE(engine.triggerCount(1), 1);
        QVERIFY(engine.observe("A", {10, 2, 0}, 2, 3000).isEmpty());
        engine.complete(trigger.token, true);
        engine.configure({second, first}, true);
        QVERIFY(!engine.ruleActive(1)); QVERIFY(engine.ruleActive(2));
        const auto next = engine.observe("B", {10, 0, 0}, 3, 3000);
        QCOMPARE(next.size(), 1); QCOMPARE(next.first().rule.number, 2);
        engine.complete(next.first().token, true);
        engine.configure({first, unrelated, second}, true);
        QVERIFY(engine.observe("B", {10, 0, 0}, 4, 3000).isEmpty());
        QCOMPARE(engine.triggerCount(2), 1);
        engine.observe("A", {10, 0, 0}, 5, 3000);
        QCOMPARE(engine.observe("A", {10, 2, 0}, 6, 3000).size(), 1);
    }
    void incrementalConfigurationResetsEditedRulesOnly() {
        auto first = jointRule(); auto second = first; second.number = 2;
        WindowColorLogicEngine engine; engine.configure({first, second});
        engine.observe("A", {10, 2, 0}, 0, 3000);
        const auto triggers = engine.observe("B", {10, 0, 0}, 1, 3000);
        QCOMPARE(triggers.size(), 2);
        second.windowConditions[0].expression = ">=3";
        engine.configure({first, second}, true);
        QVERIFY(engine.pending(triggers[0]));
        QVERIFY(!engine.pending(triggers[1]));
        QCOMPARE(engine.triggerCount(1), 1); QCOMPARE(engine.triggerCount(2), 0);
    }
    void requiresBothWindowsAndRearmsAfterFalse() {
        WindowColorLogicEngine e;
        e.configure({jointRule()});
        QVERIFY(e.observe("A", {10, 2, 0}, 0, 3000).isEmpty());
        QVERIFY(e.observe("B", {10, 0, 3}, 1, 3000).isEmpty());
        auto triggers = e.observe("B", {10, 0, 1}, 2, 3000);
        QCOMPARE(triggers.size(), 1);
        QVERIFY(e.observe("A", {10, 3, 0}, 3, 3000).isEmpty());
        e.complete(triggers.first().token, true);
        QVERIFY(e.observe("B", {10, 0, 1}, 4, 3000).isEmpty());
        QVERIFY(e.observe("A", {10, 0, 0}, 5, 3000).isEmpty());
        QCOMPARE(e.observe("A", {10, 2, 0}, 6, 3000).size(), 1);
        QCOMPARE(e.triggerCount(1), 2);
    }
    void staleMissingAndInvalidatedSamplesDoNotMatch() {
        WindowColorLogicEngine e;
        e.configure({jointRule()});
        e.observe("A", {10, 2, 0}, 0, 100);
        QVERIFY(e.observe("B", {10, 0, 0}, 100, 100).isEmpty());
        auto t = e.observe("A", {10, 2, 0}, 101, 100);
        QCOMPARE(t.size(), 1);
        e.complete(t.first().token, true);
        QVERIFY(e.ruleTriggered(1, 101));
        e.invalidate("B", 102);
        QVERIFY(!e.ruleTriggered(1, 102));
        QVERIFY(!e.conditionMet(1, 102));
        QVERIFY(e.observe("A", {10, 2, 0}, 103, 100).isEmpty());
        QCOMPARE(e.observe("B", {10, 0, 0}, 104, 100).size(), 1);
        e.expire(204);
        QVERIFY(!e.conditionMet(1, 204));
    }
    void replacingAnExpiredSampleRearmsEvenBeforeTheTimerRuns() {
        WindowColorLogicEngine engine;
        engine.configure({jointRule()});
        QVERIFY(!engine.nextExpiry());
        engine.observe("A", {10, 2, 0}, 0, 100);
        const auto triggers = engine.observe("B", {10, 0, 0}, 1, 300);
        QCOMPARE(triggers.size(), 1);
        engine.complete(triggers.first().token, true);
        QCOMPARE(engine.nextExpiry().value_or(-1), 100);
        engine.expire(99);
        QVERIFY(engine.conditionMet(1, 99));
        QVERIFY(engine.ruleTriggered(1, 99));
        QVERIFY(!engine.ruleTriggered(1, 100)); // The expiry timer has not run yet.
        QCOMPARE(engine.observe("A", {10, 2, 0}, 100, 500).size(), 1);
        QCOMPARE(engine.nextExpiry().value_or(-1), 301);
        engine.expire(301);
        QVERIFY(!engine.conditionMet(1, 301));
        QCOMPARE(engine.nextExpiry().value_or(-1), 600);
        engine.invalidate("A", 302);
        QVERIFY(!engine.nextExpiry());
    }
    void boundsOrTriggersOutsideTheRange() {
        auto rule = jointRule();
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">100|<10"), -1, "A"}};
        WindowColorLogicEngine engine; engine.configure({rule});
        QVERIFY(engine.observe("A", {200, 50, 0}, 0, 100).isEmpty());
        auto triggers = engine.observe("A", {200, 9, 0}, 1, 100);
        QCOMPARE(triggers.size(), 1);
        engine.complete(triggers.first().token, true);
        QVERIFY(engine.observe("A", {200, 10, 0}, 2, 100).isEmpty());
        QVERIFY(engine.observe("A", {200, 100, 0}, 3, 100).isEmpty());
        QCOMPARE(engine.observe("A", {200, 101, 0}, 4, 100).size(), 1);
    }
    void orCanMatchOneValidWindow() {
        auto r = jointRule(); r.triggerConditionRelation = TriggerConditionRelation::Or;
        WindowColorLogicEngine e; e.configure({r});
        QCOMPARE(e.observe("A", {10, 2, 0}, 0, 100).size(), 1);
        e.invalidate("A", 1);
        QVERIFY(!e.conditionMet(1, 1));
    }
    void invalidOrEmptyWindowConditionRemainsUnmatched()
    {
        auto rule = jointRule();
        rule.windowConditions[1].expression.clear();
        WindowColorLogicEngine engine;
        engine.configure({rule});
        QVERIFY(!engine.watches("B"));
        QVERIFY(engine.observe("A", {10, 2, 0}, 0, 100).isEmpty());
        QVERIFY(!engine.conditionMet(1, 0));

        rule.windowConditions[1].expression = QStringLiteral("invalid");
        engine.configure({rule}, true);
        QVERIFY(engine.watches("B"));
        QVERIFY(engine.observe("B", {10, 0, 0}, 1, 100).isEmpty());
        QVERIFY(!engine.conditionMet(1, 1));

        rule.triggerConditionRelation = TriggerConditionRelation::Or;
        engine.configure({rule}, true);
        QCOMPARE(engine.observe("A", {10, 2, 0}, 2, 100).size(), 1);
    }

    void rollingLimitSurvivesRepeatedShieldCrossings() {
        auto rule = jointRule();
        rule.windowConditions.removeLast();
        rule.triggerLimitSeconds = 60;
        rule.triggerLimitCount = 2;
        WindowColorLogicEngine engine;
        engine.configure({rule});
        const auto cross = [&](qint64 now) {
            engine.observe("A", {10, 0, 0}, now - 1, 70000);
            const auto triggers = engine.observe("A", {10, 2, 0}, now, 70000);
            for (const auto& trigger : triggers) { engine.complete(trigger.token, true); }
            return triggers.size();
        };
        QCOMPARE(cross(1000), 1);
        QCOMPARE(cross(31000), 1);
        QCOMPARE(cross(60999), 0);
        QVERIFY(engine.conditionMet(1, 60999));
        QVERIFY(!engine.ruleTriggered(1, 60999));
        QCOMPARE(engine.triggerCount(1), 2);
        // Reverse wait never delivers a blocked crossing late.
        QVERIFY(engine.observe("A", {10, 2, 0}, 61000, 70000).isEmpty());
        QCOMPARE(cross(61001), 1);
        QVERIFY(engine.ruleTriggered(1, 61001));
        QCOMPARE(cross(90998), 0);
        QCOMPARE(cross(91000), 1);
        QCOMPARE(engine.triggerCount(1), 4);
    }
    void limitedLoopResumesOnFreshSampleAndKeepsAccountsIndependent() {
        auto rule = jointRule();
        rule.windowConditions.removeLast();
        rule.postTriggerAction = PostTriggerAction::Loop;
        rule.triggerLimitSeconds = 10;
        rule.triggerLimitCount = 1;
        rule.definitionNumber = 7;
        WindowColorLogicEngine engine;
        engine.configure({rule});
        const auto first = engine.observe("A", {10, 2, 0}, 0, 100);
        QCOMPARE(first.size(), 1);
        engine.complete(first.first().token, true);
        engine.expire(100);
        QVERIFY(!engine.nextExpiry());

        auto other = rule;
        other.number = 2;
        other.windowConditions.first().replicaId = "B";
        other.targetReplicaId = "B";
        engine.configure({rule, other}, true);
        QVERIFY(engine.observe("A", {10, 2, 0}, 200, 20000).isEmpty());
        QCOMPARE(engine.observe("B", {10, 2, 0}, 200, 20000).size(), 1);
        QVERIFY(engine.observe("A", {10, 2, 0}, 9999, 20000).isEmpty());
        QCOMPARE(engine.observe("A", {10, 2, 0}, 10000, 20000).size(), 1);
        QCOMPARE(engine.triggerCount(1), 2);
        QCOMPARE(engine.triggerCount(2), 1);
    }
    void notificationLimitSurvivesObservationResetWithoutCountingActions() {
        auto rule = jointRule();
        rule.windowConditions.removeLast();
        rule.triggerLimitCount = 1;
        WindowColorLogicEngine engine;
        engine.configure({rule});
        const auto first = engine.observe("A", {10, 2, 0}, 0, 100, true);
        QCOMPARE(first.size(), 1);
        engine.suppress(first.first().token);
        engine.resetObservations();
        QVERIFY(engine.observe("A", {10, 2, 0}, 1000, 100, true).isEmpty());
        QCOMPARE(engine.observe("A", {10, 2, 0}, 60000, 100, true).size(), 1);
        QCOMPARE(engine.triggerCount(1), 0);
    }
    void limitedJumpWaitsForCapacityAndStillRequiresAMatch() {
        auto rule = jointRule();
        rule.windowConditions.removeLast();
        rule.postTriggerAction = PostTriggerAction::Jump;
        rule.jumpToRule = 2;
        rule.triggerLimitCount = 1;
        auto other = rule;
        other.number = 2;
        other.enabled = false;
        WindowColorLogicEngine engine;
        engine.configure({rule, other});
        const auto first = engine.observe("A", {10, 2, 0}, 0, 90000);
        QCOMPARE(first.size(), 1);
        engine.complete(first.first().token, true);
        QVERIFY(engine.ruleActive(2));
        QVERIFY(engine.toggleRules(1, 2));
        QVERIFY(engine.observe("A", {10, 2, 0}, 100, 90000).isEmpty());
        QVERIFY(engine.ruleActive(1));
        QVERIFY(engine.observe("A", {10, 0, 0}, 60000, 90000).isEmpty());
        QCOMPARE(engine.observe("A", {10, 2, 0}, 60001, 90000).size(), 1);
    }
    void loopWaitsForCompletionAndNextSample() {
        auto r = jointRule(); r.postTriggerAction = PostTriggerAction::Loop;
        WindowColorLogicEngine e; e.configure({r});
        e.observe("A", {10, 2, 0}, 0, 100);
        auto t = e.observe("B", {10, 0, 0}, 1, 100);
        QVERIFY(e.observe("A", {10, 2, 0}, 2, 100).isEmpty());
        const auto completed = e.complete(t.first().token, true);
        QVERIFY(!completed.clearFlash);
        QVERIFY(!completed.syncSampling);
        QCOMPARE(e.observe("A", {10, 2, 0}, 3, 100).size(), 1);
    }
    void suppressedAndFailedFeedbackDoNotReplay() {
        auto r = jointRule(); r.postTriggerAction = PostTriggerAction::Loop;
        WindowColorLogicEngine e; e.configure({r});
        e.observe("A", {10, 2, 0}, 0, 100);
        const auto t = e.observe("B", {10, 0, 0}, 1, 100).first();
        e.suppress(t.token);
        QVERIFY(e.observe("A", {10, 2, 0}, 2, 100).isEmpty());
        e.configure({r});
        e.observe("A", {10, 2, 0}, 3, 100);
        const auto next = e.observe("B", {10, 0, 0}, 4, 100).first();
        QVERIFY(next.token != t.token);
        e.complete(t.token, true);
        QVERIFY(e.pending(next));
        e.complete(next.token, false);
        QVERIFY(e.observe("A", {10, 2, 0}, 5, 100).isEmpty());
    }
    void jumpActivatesDestinationAfterFeedback() {
        auto r = jointRule(); r.postTriggerAction = PostTriggerAction::Jump; r.jumpToRule = 2;
        auto next = r; next.number = 2; next.enabled = false;
        next.postTriggerAction = PostTriggerAction::ReverseWait;
        WindowColorLogicEngine e; e.configure({r, next});
        QVERIFY(e.ruleActive(1)); QVERIFY(!e.ruleActive(2));
        e.observe("A", {10, 2, 0}, 0, 100);
        auto t = e.observe("B", {10, 0, 0}, 1, 100);
        QCOMPARE(t.size(), 1); QCOMPARE(t.first().rule.number, 1);
        const auto completed = e.complete(t.first().token, true);
        QVERIFY(completed.syncSampling);
        QVERIFY(!completed.clearFlash);
        QVERIFY(!e.ruleActive(1)); QVERIFY(e.ruleActive(2));
        t = e.observe("A", {10, 2, 0}, 2, 100);
        QCOMPARE(t.size(), 1); QCOMPARE(t.first().rule.number, 2);
    }
    void reverseWaitEndsTheFlashEvenOnFailureAndIgnoresDuplicateCompletion() {
        for (bool success : {false, true}) {
            WindowColorLogicEngine engine;
            engine.configure({jointRule()});
            engine.observe("A", {10, 2, 0}, 0, 100);
            const auto trigger = engine.observe("B", {10, 0, 0}, 1, 100).first();
            const auto completed = engine.complete(trigger.token, success);
            QVERIFY(completed.clearFlash);
            QVERIFY(!completed.syncSampling);
            QVERIFY(engine.ruleTriggered(1, 2));
            QVERIFY(engine.observe("A", {10, 2, 0}, 2, 100).isEmpty());
            const auto duplicate = engine.complete(trigger.token, true);
            QVERIFY(!duplicate.clearFlash);
            QVERIFY(!duplicate.syncSampling);
        }
    }
    void jumpWithoutDestinationStillStopsSamplingOnlyOnSuccess() {
        for (int destination : {0, 99}) {
            auto rule = jointRule();
            rule.postTriggerAction = PostTriggerAction::Jump;
            rule.jumpToRule = destination;
            WindowColorLogicEngine engine;
            engine.configure({rule});
            engine.observe("A", {10, 2, 0}, 0, 100);
            const auto first = engine.observe("B", {10, 0, 0}, 1, 100).first();
            const auto failed = engine.complete(first.token, false);
            QVERIFY(!failed.clearFlash);
            QVERIFY(!failed.syncSampling);
            QVERIFY(engine.ruleActive(1));
            QVERIFY(engine.observe("A", {10, 2, 0}, 2, 100).isEmpty());
            engine.observe("A", {10, 0, 0}, 3, 100);
            const auto next = engine.observe("A", {10, 2, 0}, 4, 100).first();
            QVERIFY(!engine.complete(first.token, true).syncSampling);
            QVERIFY(engine.pending(next));
            QVERIFY(engine.complete(next.token, true).syncSampling);
            QVERIFY(!engine.ruleActive(1));
            QVERIFY(engine.requiredColors("A").isEmpty());
        }
    }
    void jumpingToAnAlreadyTriggeredRulePreservesItsFeedbackAndRearmsItsEdge() {
        auto source = jointRule();
        source.postTriggerAction = PostTriggerAction::Jump;
        source.jumpToRule = 2;
        auto target = jointRule();
        target.number = 2;
        WindowColorLogicEngine engine;
        engine.configure({source, target});
        engine.observe("A", {10, 2, 0}, 0, 100);
        const auto triggers = engine.observe("B", {10, 0, 0}, 1, 100);
        QCOMPARE(triggers.size(), 2);
        QVERIFY(engine.complete(triggers.first().token, true).syncSampling);
        QVERIFY(engine.pending(triggers.last()));
        QVERIFY(engine.complete(triggers.last().token, true).clearFlash);
        const auto next = engine.observe("A", {10, 2, 0}, 2, 100);
        QCOMPARE(next.size(), 1);
        QCOMPARE(next.first().rule.number, 2);
    }
    void pendingJumpTargetNeedsAFreshMatchBeforeItCanJumpAgain() {
        for (bool freshMatch : {false, true}) {
            auto source = jointRule();
            source.postTriggerAction = PostTriggerAction::Jump;
            source.jumpToRule = 2;
            auto target = source;
            target.number = 2;
            target.jumpToRule = 1;
            WindowColorLogicEngine engine;
            engine.configure({source, target});
            engine.observe("A", {10, 2, 0}, 0, 100);
            const auto triggers = engine.observe("B", {10, 0, 0}, 1, 100);
            QCOMPARE(triggers.size(), 2);
            QVERIFY(engine.complete(triggers.first().token, true).syncSampling);
            if (freshMatch) {
                QVERIFY(engine.observe("A", {10, 2, 0}, 2, 100).isEmpty());
            }
            QVERIFY(engine.complete(triggers.last().token, true).syncSampling);
            QCOMPARE(engine.ruleActive(1), freshMatch);
            QCOMPARE(engine.ruleActive(2), !freshMatch);
        }
    }
    void selectingRuleCancelsOldTriggerAndPreservesRepeatedTarget() {
        auto warning = jointRule();
        warning.postTriggerAction = PostTriggerAction::Jump;
        warning.jumpToRule = 3;
        auto reverse = warning; reverse.number = 2; reverse.enabled = false;
        auto other = reverse; other.number = 3;
        WindowColorLogicEngine engine;
        engine.configure({warning, reverse, other});
        QVERIFY(engine.transitionRules({2}, {3}).isEmpty());
        QVERIFY(engine.transitionRules({1}, {9}).isEmpty());
        engine.observe("A", {10, 2, 0}, 0, 100);
        const auto first = engine.observe("B", {10, 0, 0}, 1, 100);
        QCOMPARE(first.size(), 1);
        QCOMPARE(engine.transitionRules({1}, {2}), (QSet<int>{1, 2}));
        QVERIFY(!engine.pending(first.first()));
        engine.complete(first.first().token, true);
        QVERIFY(!engine.ruleActive(3));
        const auto second = engine.observe("A", {10, 2, 0}, 2, 100);
        QCOMPARE(second.size(), 1);
        QCOMPARE(second.first().rule.number, 2);
        QVERIFY(engine.transitionRules({1}, {2}).isEmpty());
        QVERIFY(engine.transitionRules({}, {2}).isEmpty());
        QVERIFY(engine.pending(second.first()));
        engine.expire(102);
        engine.complete(second.first().token, true);
        QVERIFY(engine.ruleActive(2));
        QVERIFY(engine.observe("B", {10, 0, 0}, 103, 100).isEmpty());
        QCOMPARE(engine.observe("A", {10, 2, 0}, 104, 100).size(), 1);
        QCOMPARE(engine.transitionRules({2}, {}), QSet<int>{2});
        QVERIFY(engine.requiredColors("A").isEmpty());
        QCOMPARE(engine.transitionRules({}, {1}), QSet<int>{1});
        QVERIFY(!engine.requiredColors("A").isEmpty());
        QVERIFY(engine.ruleActive(1));
        QVERIFY(!engine.ruleActive(2));
    }

    void middleClickSwitchAlternatesActiveRules() {
        auto warning = jointRule();
        auto reverse = warning; reverse.number = 2; reverse.enabled = false;
        WindowColorLogicEngine engine; engine.configure({warning, reverse});
        QVERIFY(engine.ruleActive(1)); QVERIFY(!engine.ruleActive(2));
        engine.observe("A", {10, 2, 0}, 0, 100);
        auto triggers = engine.observe("B", {10, 0, 0}, 1, 100);
        QCOMPARE(triggers.size(), 1);
        QCOMPARE(triggers.first().rule.number, 1);
        engine.suppress(triggers.first().token);
        QVERIFY(engine.toggleRules(1, 2));
        QVERIFY(!engine.ruleActive(1)); QVERIFY(engine.ruleActive(2));
        engine.observe("A", {10, 0, 0}, 2, 100);
        triggers = engine.observe("A", {10, 2, 0}, 3, 100);
        QCOMPARE(triggers.size(), 1);
        QCOMPARE(triggers.first().rule.number, 2);
        engine.suppress(triggers.first().token);
        QVERIFY(engine.toggleRules(1, 2));
        engine.observe("A", {10, 0, 0}, 4, 100);
        triggers = engine.observe("A", {10, 2, 0}, 5, 100);
        QCOMPARE(triggers.size(), 1);
        QCOMPARE(triggers.first().rule.number, 1);
    }
    void expiredFeedbackCannotJumpToAnotherRule() {
        auto r = jointRule(); r.postTriggerAction = PostTriggerAction::Jump; r.jumpToRule = 2;
        auto next = r; next.number = 2; next.enabled = false;
        WindowColorLogicEngine e; e.configure({r, next});
        e.observe("A", {10, 2, 0}, 0, 100);
        auto t = e.observe("B", {10, 0, 0}, 1, 100);
        e.expire(101);
        const auto expired = e.complete(t.first().token, true);
        QVERIFY(!expired.syncSampling);
        QVERIFY(!expired.clearFlash);
        e.observe("A", {10, 2, 0}, 102, 100);
        t = e.observe("B", {10, 0, 0}, 103, 100);
        QCOMPARE(t.size(), 1);
        QCOMPARE(t.first().rule.number, 1);
    }
    void independentRulesCanShareAWindow() {
        auto r = jointRule(); auto next = r; next.number = 2;
        next.windowConditions = {{QStringLiteral("白色"), QStringLiteral(">=2"), -1, QStringLiteral("A")}};
        WindowColorLogicEngine e; e.configure({r, next});
        QCOMPARE(e.requiredColors("A").size(), 2);
        auto t = e.observe("A", {10, 2, 2}, 0, 100);
        QCOMPARE(t.size(), 1); QCOMPARE(t.first().rule.number, 2);
        t = e.observe("B", {10, 0, 0}, 1, 100);
        QCOMPARE(t.size(), 1); QCOMPARE(t.first().rule.number, 1);
    }
    void notificationsAndModeChangesPreserveExecutionCounts() {
        WindowColorLogicEngine e; e.configure({jointRule()});
        e.observe("A", {10, 2, 0}, 0, 100);
        auto t = e.observe("B", {10, 0, 0}, 1, 100);
        e.complete(t.first().token, true);
        QCOMPARE(e.triggerCount(1), 1);
        e.resetObservations();
        e.observe("A", {10, 2, 0}, 2, 100, true);
        t = e.observe("B", {10, 0, 0}, 3, 100, true);
        QCOMPARE(t.size(), 1);
        e.suppress(t.first().token);
        QCOMPARE(e.triggerCount(1), 1);
        QVERIFY(e.observe("B", {10, 0, 0}, 4, 100, true).isEmpty());
    }
    void persistsBindingsAndRepairsDuplicateIds() {
        auto r = jointRule(); r.jumpToRule = 7; r.enabled = false;
        r.windowSwitches = {{QStringLiteral("B"), QColor(12, 34, 56), 7}};
        const auto parsed = ConfigSerialization::parseColorRules(
            QJsonArray{ConfigSerialization::colorRuleToJson(r)}, nullptr);
        QCOMPARE(parsed.size(), 1); QVERIFY(parsed.first() == r);
        ReplicaConfig replica; replica.id = "stable";
        const auto json = ConfigSerialization::replicaToJson(replica);
        auto replicas = ConfigSerialization::parseReplicas(QJsonArray{json, json, QJsonObject{}});
        QCOMPARE(replicas.first().id, QStringLiteral("stable"));
        QVERIFY(replicas[1].id != replicas[0].id);
        QVERIFY(!replicas[2].id.isEmpty());
    }
    void legacySlotsMigrateOnceWithJumpPairAndDistinctWindows() {
        AppConfig config;
        ColorRule r; r.number = 1; r.triggerCondition1 = {QStringLiteral("红色"), QStringLiteral(">=2")};
        r.postTriggerAction = PostTriggerAction::Jump;
        config.colorRules = {r};
        ReplicaConfig a; a.colorLogicSlotRule[0] = 1; a.colorLogicSlotRule[1] = 1;
        a.colorLogicEnabled = true; a.activeColorLogicSlot = 2;
        config.replicas = {a, a};
        migrateWindowColorLogic(config);
        QVERIFY(config.replicas[0].id != config.replicas[1].id);
        const auto rules = config.colorRules;
        int bound = 0; int enabled = 0;
        for (const auto& rule : rules) {
            if (rule.windowConditions.isEmpty()) { continue; }
            ++bound; enabled += rule.enabled;
            QVERIFY(rule.jumpToRule > 0);
            QCOMPARE(rule.targetReplicaId, rule.windowConditions.first().replicaId);
        }
        QCOMPARE(bound, 4); QCOMPARE(enabled, 2);
        migrateWindowColorLogic(config);
        QVERIFY(config.colorRules == rules);
        QCOMPARE(config.replicas.first().colorLogicSlotRule[0], 0);
    }
};
QTEST_GUILESS_MAIN(WindowColorLogicEngineTest)
#include "window_color_logic_engine_test.moc"
