#include <QtTest>
#include <QJsonArray>
#include <QJsonObject>
#include "config/serialization/application_options_json.h"
#include "config/config_validation.h"
#include "config/serialization/quick_switch_json.h"
#include "config/serialization/replicas_json.h"
#include "config/serialization/presets_json.h"
#include "config/serialization/color_rules_json.h"
#include "config/serialization/region_presets_json.h"
#include "config/serialization/page_partition_json.h"
#include "config/startup_config.h"
#include "features/color_rule/logic_binding_plan.h"
#include "features/quick_switch/quick_switch_keys.h"
#include "features/color_rule/trigger_condition.h"
#include "features/replica/replica_sampling_plan.h"

using namespace ConfigSerialization;

class ConfigModulesTest final : public QObject
{
    Q_OBJECT
private slots:
    void replicaSamplingCombinesTargetsAndSuspendsWithoutSharedRules()
    {
        const QRect region(5, 10, 20, 30);
        const PixelColorTarget display{QStringLiteral("#123456"), 0};
        const PixelColorTarget shared{display.color, 12};
        const PixelColorTarget local{QStringLiteral("#abcdef"), 5};
        const QList<PixelColorTarget> displayColors{display};
        const QList<PixelColorTarget> sharedColors{display, shared};
        ColorRule assigned;
        assigned.number = 3;
        assigned.triggerCondition1 = {local.color, QStringLiteral(">=2"), local.tolerance};
        assigned.triggerCondition2 = {QStringLiteral("invalid-color"), QStringLiteral(">=2")};
        ColorRule unassigned = assigned;
        unassigned.number = 4;
        unassigned.triggerCondition1.pixel = QStringLiteral("#ffffff");
        const QList<ColorRule> rules{assigned, unassigned};
        constexpr int interval = 3000;
        constexpr std::uintptr_t hwnd = 123;

        QVERIFY(!planReplicaSampling(std::nullopt, region, interval, false, displayColors, {}, rules, {3, 0}));
        QVERIFY(!planReplicaSampling(hwnd, region, kStatisticsIntervalDisabledMs, false, displayColors, {}, rules, {3, 0}));
        QVERIFY(!planReplicaSampling(hwnd, region, interval, true, displayColors, {}, rules, {3, 0}));
        const auto localPlan = planReplicaSampling(hwnd, region, interval, false, displayColors, {}, rules, {3, 0});
        QVERIFY(localPlan);
        QCOMPARE(localPlan->targets, (QList<PixelColorTarget>{display, local}));
        const auto sharedPlan = planReplicaSampling(hwnd, region, interval, true, displayColors, sharedColors, rules, {3, 0});
        QVERIFY(sharedPlan);
        QCOMPARE(sharedPlan->targets, (QList<PixelColorTarget>{display, shared, local}));
        QCOMPARE(sharedPlan->intervalMs, interval);
        QCOMPARE(sharedPlan->source, hwnd);
        QVERIFY(sharedPlan->region == region);
    }

    void startupMigratesLogicBeforeReconcilingPresetBindings_data()
    {
        QTest::addColumn<bool>("hasSavedBindings");
        QTest::newRow("legacy-preset-infers-binding") << false;
        QTest::newRow("empty-binding-snapshot-disables-binding") << true;
    }

    void startupMigratesLogicBeforeReconcilingPresetBindings()
    {
        QFETCH(bool, hasSavedBindings);
        AppConfig config;
        ReplicaConfig cached;
        cached.sourceTitle = QStringLiteral("EVE - Cached");
        config.replicas = {cached};

        const QString regionName = QStringLiteral("overview");
        const QRect region(5, 10, 100, 200);
        config.regionPresets.append({regionName, region, 1500});
        ColorRule rule;
        rule.number = 1;
        rule.triggerCondition1 = {QStringLiteral("红色"), QStringLiteral(">=20")};
        config.colorRules = {rule};

        ReplicaConfig saved;
        saved.sourceTitle = QStringLiteral("EVE - Preset");
        saved.capturedRegion = region;
        saved.colorLogicEnabled = true;
        saved.colorLogicSlotRule[0] = rule.number;
        auto& preset = config.presets[0];
        preset.hasConfig = true;
        preset.replicas = {saved};
        if (hasSavedBindings) {
            preset.logicBindings.emplace();
        }

        prepareStartupConfig(config);

        QCOMPARE(config.defaultPresetSlot, 1);
        QCOMPARE(config.replicas.size(), 1);
        QCOMPARE(config.replicas.first().id, saved.id);
        QCOMPARE(config.replicas.first().colorLogicSlotRule[0], 0);
        const QString regionId = logicRegionPresetId(config.regionPresets.first());
        QCOMPARE(config.colorRules.first().targetReplicaId, regionId);
        QCOMPARE(config.colorRules.first().windowConditions.size(), 1);
        QCOMPARE(config.colorRules.first().windowConditions.first().replicaId, regionId);
        QCOMPARE(config.logicBindings.size(), 1);
        const auto& binding = config.logicBindings.first();
        QCOMPARE(binding.sourceTitle, saved.sourceTitle);
        QCOMPARE(binding.ruleNumber, rule.number);
        QCOMPARE(binding.enabled, !hasSavedBindings);
        if (!hasSavedBindings) {
            QCOMPARE(binding.windowIds.value(regionId), saved.id);
        }
    }

    void triggerSettingsMigrateAndPreferNewValues()
    {
        QuickSwitchConfig config;
        parseQuickSwitchConfig({}, config);
        QCOMPARE(config.triggerSwitchKey, kDefaultTriggerSwitchKey);
        QCOMPARE(config.triggerSwitchRecentSeconds, 10);
        QCOMPARE(config.activeCycleGroup, -1);

        QJsonObject legacy{
            {QStringLiteral("radialSwitchKey"), QStringLiteral("keyboardvk:41:0")},
            {QStringLiteral("radialSwitchRecentSeconds"), 37},
            {QStringLiteral("radialAccounts"), QJsonArray{QJsonObject{
                {QStringLiteral("windowTitle"), QStringLiteral(" EVE - Pilot ")},
                {QStringLiteral("nickname"), QStringLiteral(" 矿工 ")},
                {QStringLiteral("position"), 8},
            }}},
        };
        parseQuickSwitchConfig(legacy, config);
        QCOMPARE(config.triggerSwitchKey, QStringLiteral("KeyboardVK:41:0"));
        QCOMPARE(config.triggerSwitchRecentSeconds, 37);
        QCOMPARE(accountNickname(QStringLiteral("EVE - Pilot"), config.accounts), QStringLiteral("矿工"));
        const auto saved = quickSwitchConfigToJson(config);
        QVERIFY(!saved.contains(QStringLiteral("radialSwitchKey")));
        QVERIFY(!saved.contains(QStringLiteral("radialSwitchRecentSeconds")));
        QVERIFY(!saved.contains(QStringLiteral("radialAccounts")));
        const auto accounts = saved.value(QStringLiteral("accounts")).toArray();
        QCOMPARE(accounts.size(), 1);
        QVERIFY(!accounts.first().toObject().contains(QStringLiteral("position")));
        QuickSwitchConfig decoded;
        parseQuickSwitchConfig(saved, decoded);
        QCOMPARE(decoded.triggerSwitchKey, config.triggerSwitchKey);
        QCOMPARE(decoded.triggerSwitchRecentSeconds, 37);
        QCOMPARE(decoded.accounts, config.accounts);

        legacy.insert(QStringLiteral("triggerSwitchKey"), QStringLiteral("KeyboardVK:42:0"));
        legacy.insert(QStringLiteral("triggerSwitchRecentSeconds"), -1);
        legacy.insert(QStringLiteral("accounts"), QJsonArray{});
        parseQuickSwitchConfig(legacy, decoded);
        QCOMPARE(decoded.triggerSwitchKey, QStringLiteral("KeyboardVK:42:0"));
        QCOMPARE(decoded.triggerSwitchRecentSeconds, 1);
        QVERIFY(decoded.accounts.isEmpty());
        parseQuickSwitchConfig({{QStringLiteral("triggerSwitchRecentSeconds"), 99999}}, decoded);
        QCOMPARE(decoded.triggerSwitchRecentSeconds, 3600);
    }

    void logicShortcutsRoundTripAndRejectAmbiguousOrInvalidKeys()
    {
        QuickSwitchConfig config;
        config.logicShortcuts = {
            {"keyboardvk:52:0", Qt::ShiftModifier, 0, 8, true},
            {"KeyboardVK:52:0", Qt::ShiftModifier, 3, 9},
            {"KeyboardVK:52:0", Qt::ControlModifier | Qt::AltModifier, 8, 9, true},
            {"PageDown", 0, 7, 0},
            {"Mouse4", 0, 0, 2}, {"KeyboardVK:a0:0", 0, 0, 3},
            {"KeyboardVK:5b:1", 0, 0, 3}, {"PageUp", -1, 0, 4},
            {"PageUp", 0, 0, 0}, {"PageUp", 0, 4, 4},
            {"PageUp", 0, -2, 4}, {"PageUp", 0, 4, -1},
            {"PageUp", 0, kLegacyAnyLogicRule, 0}
        };
        const QList<LogicShortcut> expected{
            {"KeyboardVK:52:0", Qt::ShiftModifier, 0, 8},
            {"KeyboardVK:52:0", Qt::ControlModifier | Qt::AltModifier, 8, 9, true},
            {"PageDown", 0, 7, 0}
        };
        const auto json = quickSwitchConfigToJson(config);
        QCOMPARE(json.value("logicShortcuts").toArray().size(), expected.size());
        QuickSwitchConfig decoded;
        parseQuickSwitchConfig(json, decoded);
        QCOMPARE(decoded.logicShortcuts, expected);
        parseQuickSwitchConfig({}, decoded);
        QVERIFY(decoded.logicShortcuts.isEmpty());
    }

    void logicShortcutsPreserveLegacySourceAndRejectIncompleteTransitions()
    {
        const QJsonArray shortcuts{
            QJsonObject{{"key", "PageUp"}, {"modifiers", 0}, {"ruleNumber", 7}},
            QJsonObject{{"key", "PageDown"}, {"modifiers", 0}, {"fromRule", 8}, {"ruleNumber", 7}},
            QJsonObject{{"key", "PageDown"}, {"modifiers", 0}, {"toRule", 9}},
            QJsonObject{{"key", "PageDown"}, {"modifiers", 0}, {"fromRule", "8"}, {"toRule", 9}},
            QJsonObject{{"key", "PageDown"}, {"modifiers", 0}, {"fromRule", 8}, {"toRule", 1.5}},
            QJsonObject{{"key", "PageDown"}, {"modifiers", 0}, {"ruleNumber", 0}},
            QJsonObject{{"key", "PageDown"}, {"modifiers", 0}, {"fromRule", 8}, {"toRule", 9},
                        {"ruleNumber", 7}}
        };
        QuickSwitchConfig config;
        parseQuickSwitchConfig({{"logicShortcuts", shortcuts}}, config);
        const QList<LogicShortcut> expected{
            {"PageUp", 0, kLegacyAnyLogicRule, 7},
            {"PageDown", 0, 8, 9}
        };
        QCOMPARE(config.logicShortcuts, expected);
        const auto saved = quickSwitchConfigToJson(config);
        const auto migrated = saved.value("logicShortcuts").toArray().first().toObject();
        QCOMPARE(migrated.value("fromRule").toInt(), kLegacyAnyLogicRule);
        QCOMPARE(migrated.value("toRule").toInt(), 7);
        QVERIFY(!migrated.contains("ruleNumber"));
        QuickSwitchConfig reloaded;
        parseQuickSwitchConfig(saved, reloaded);
        QCOMPARE(reloaded.logicShortcuts, expected);
    }

    void cycleGroupsPreserveSlotsCustomOrderAndOfflineMembers()
    {
        QuickSwitchConfig config;
        QVERIFY(!config.cycleGroups[0].customOrder);
        config.cycleGroups[0] = {QStringLiteral("默认排序"), {QStringLiteral("B")}};
        config.cycleGroups[3] = {QStringLiteral("自定义"),
                                 {QStringLiteral("离线"), QStringLiteral("B"), QStringLiteral("A")}, true};
        config.activeCycleGroup = 3;
        const auto json = quickSwitchConfigToJson(config);
        QCOMPARE(json.value(QStringLiteral("cycleGroups")).toArray().size(), kMaxCycleGroups);
        QuickSwitchConfig decoded;
        parseQuickSwitchConfig(json, decoded);
        QCOMPARE(decoded.activeCycleGroup, 3);
        QVERIFY(decoded.cycleGroups == config.cycleGroups);

        decoded.activeCycleGroup = kMaxCycleGroups;
        QCOMPARE(quickSwitchConfigToJson(decoded).value(QStringLiteral("activeCycleGroup")).toInt(), -1);
        const QJsonObject group{
            {QStringLiteral("name"), QStringLiteral(" 组 ")},
            {QStringLiteral("members"), QJsonArray{QStringLiteral(" B "), 5, QStringLiteral(" "),
                                                   QStringLiteral("A"), QStringLiteral("B")}},
        };
        parseQuickSwitchConfig({
            {QStringLiteral("cycleGroups"), QJsonArray{group, 3, group, group, group}},
            {QStringLiteral("activeCycleGroup"), -2},
        }, decoded);
        QCOMPARE(decoded.activeCycleGroup, -1);
        const CycleGroup expected{QStringLiteral("组"), {QStringLiteral("B"), QStringLiteral("A")}};
        QCOMPARE(decoded.cycleGroups[0], expected);
        QCOMPARE(decoded.cycleGroups[1], CycleGroup{});
        QCOMPARE(decoded.cycleGroups[3], expected);
        parseQuickSwitchConfig({}, decoded);
        QVERIFY(decoded.cycleGroups == QuickSwitchConfig{}.cycleGroups);
    }

    void statisticsIntervalsMigrateLegacyFastValuesAndPreserveDisabledAndSlowValues()
    {
        for (const int milliseconds : {0, 500, 1000, 1500, 2500, 10000}) {
            const int expected = milliseconds > 0 && milliseconds < 1500 ? 1500 : milliseconds;
            const QJsonObject object{{QStringLiteral("name"), QStringLiteral("region")},
                {QStringLiteral("width"), 10}, {QStringLiteral("height"), 10},
                {QStringLiteral("statisticsIntervalMs"), milliseconds}};
            const auto replicas = parseReplicas(QJsonArray{object});
            QCOMPARE(replicas.first().statisticsIntervalMs, expected);
            const auto regions = parseRegionPresets(QJsonArray{object});
            QCOMPARE(regions.first().statisticsIntervalMs, expected);
            const auto preset = parsePresetObject(QJsonObject{
                {QStringLiteral("replicas"), QJsonArray{object}}});
            QCOMPARE(preset.replicas.first().statisticsIntervalMs, expected);
            QCOMPARE(isValidStatisticsIntervalMs(milliseconds), milliseconds == expected);
        }
        QCOMPARE(ReplicaConfig{}.statisticsIntervalMs, 1500);
        QCOMPARE(RegionPreset{}.statisticsIntervalMs, 1500);
    }

    void graphicsCaptureDefaultsOnAndRespectsSavedBackend()
    {
        AppConfig config;
        QVERIFY(config.useGraphicsCapture);
        config.useGraphicsCapture = false;
        parseApplicationOptions({}, config);
        QVERIFY(config.useGraphicsCapture);
        parseApplicationOptions({{QStringLiteral("useGraphicsCapture"), QJsonValue::Null}}, config);
        QVERIFY(config.useGraphicsCapture);
        for (bool enabled : {false, true}) {
            config.useGraphicsCapture = enabled;
            AppConfig restored;
            parseApplicationOptions(applicationOptionsToJson(config), restored);
            QCOMPARE(restored.useGraphicsCapture, enabled);
        }
    }

    void independentSerializersPreserveSectionLayout()
    {
        AppConfig config;
        config.keepInTray = true;
        config.defaultPresetSlot = 2;
        config.automaticActivationCooldownMs = 6500;
        ReplicaConfig replica;
        replica.sourceTitle = QStringLiteral("EVE - account");
        replica.position = QPoint(-1920, 100);
        replica.capturedRegion = QRect(10, 20, 80, 90);
        config.replicas.append(replica);
        config.quickSwitch.previousClientKeys = {QStringLiteral("Mouse4")};
        config.quickSwitch.nextClientKeys = {QStringLiteral("KeyboardVK:41:0")};
        const auto section = replicasSectionToJson(config);
        QVERIFY(section.value(QStringLiteral("replicas")).isArray());
        QVERIFY(section.value(QStringLiteral("keepInTray")).toBool());
        QCOMPARE(section.value(QStringLiteral("defaultPresetSlot")).toInt(), 2);
        QVERIFY(!section.contains(QStringLiteral("options")));
        QVERIFY(!section.contains(QStringLiteral("quickSwitch")));
        AppConfig decoded;
        decoded.replicas = parseReplicas(section.value(QStringLiteral("replicas")).toArray());
        parseApplicationOptions(section, decoded);
        parseQuickSwitchConfig(section, decoded.quickSwitch);
        QCOMPARE(decoded.replicas, config.replicas);
        QCOMPARE(decoded.keepInTray, config.keepInTray);
        QCOMPARE(decoded.automaticActivationCooldownMs, config.automaticActivationCooldownMs);
        QCOMPARE(decoded.quickSwitch.previousClientKeys, config.quickSwitch.previousClientKeys);
        QCOMPARE(decoded.quickSwitch.nextClientKeys, config.quickSwitch.nextClientKeys);
        PresetConfig preset;
        preset.name = QStringLiteral("test");
        preset.hasConfig = true;
        preset.replicas = config.replicas;
        const auto presetJson = presetToJson(preset);
        QCOMPARE(presetJson.size(), 3);
        QVERIFY(!presetJson.contains(QStringLiteral("previousClientKeys")));
        QVERIFY(parsePresetObject(presetJson) == preset);
    }

    void hotkeySerializationRejectsConflictsAndNormalizesAccounts()
    {
        const QJsonObject object{
            {QStringLiteral("previousClientKeys"),
             QJsonArray{QStringLiteral("keyboardvk:21:1"), QStringLiteral("PageUp"), 123,
                        QStringLiteral("bad")}},
            {QStringLiteral("nextClientKeys"),
             QJsonArray{QStringLiteral("PageUp"), QStringLiteral("Mouse5")}},
            {QStringLiteral("radialSwitchKey"), QStringLiteral("Mouse4")},
            {QStringLiteral("radialAccounts"),
             QJsonArray{QJsonObject{{QStringLiteral("windowTitle"), QStringLiteral(" B ")},
                                    {QStringLiteral("position"), 8}},
                        QJsonObject{{QStringLiteral("windowTitle"), QStringLiteral("A")},
                                    {QStringLiteral("position"), 2}},
                        QJsonObject{{QStringLiteral("windowTitle"), QStringLiteral("B")},
                                    {QStringLiteral("position"), 1}}}}};
        AppConfig config;
        parseQuickSwitchConfig(object, config.quickSwitch);
        QCOMPARE(config.quickSwitch.previousClientKeys, QStringList{QStringLiteral("PageUp")});
        QCOMPARE(config.quickSwitch.nextClientKeys, QStringList{QStringLiteral("Mouse5")});
        QCOMPARE(config.quickSwitch.triggerSwitchKey, kDefaultTriggerSwitchKey);
        QCOMPARE(config.quickSwitch.accounts.size(), 2);
        QCOMPARE(config.quickSwitch.accounts.first().windowTitle, QStringLiteral("B"));
        QCOMPARE(config.quickSwitch.accounts.last().windowTitle, QStringLiteral("A"));
        AppConfig roundTrip;
        parseQuickSwitchConfig(quickSwitchConfigToJson(config.quickSwitch), roundTrip.quickSwitch);
        QCOMPARE(roundTrip.quickSwitch.accounts, config.quickSwitch.accounts);
        QCOMPARE(roundTrip.quickSwitch.previousClientKeys, config.quickSwitch.previousClientKeys);
        QCOMPARE(normalizeQuickSwitchKeys(
                     {QStringLiteral("Mouse4"), QStringLiteral("Mouse4"), QStringLiteral("bad")}),
                 QStringList{QStringLiteral("Mouse4")});
    }

    void legacyKeysAndColorRulesStillMigrateWithoutStorage()
    {
        AppConfig config;
        parseQuickSwitchConfig({{QStringLiteral("previousClientKey"), QStringLiteral("Mouse4")},
                                {QStringLiteral("nextClientKey"), QStringLiteral("Mouse5")}},
                               config.quickSwitch);
        QCOMPARE(config.quickSwitch.previousClientKeys, QStringList{QStringLiteral("Mouse4")});
        QCOMPARE(config.quickSwitch.nextClientKeys, QStringList{QStringLiteral("Mouse5")});
        int nextNumber = 1;
        const auto rules =
            parseColorRules(QJsonArray{QJsonObject{
                                {QStringLiteral("number"), 9},
                                {QStringLiteral("triggerPixel"), QStringLiteral("红色")},
                                {QStringLiteral("triggerCondition"), QStringLiteral(">=20")},
                                {QStringLiteral("triggerFeedback"), QStringLiteral("弹窗")},
                                {QStringLiteral("conditionLimit"), QStringLiteral("跳转至状态")}}},
                            &nextNumber);
        QCOMPARE(rules.size(), 1);
        QCOMPARE(nextNumber, 10);
        QCOMPARE(rules.first().triggerCondition1.expression, QStringLiteral(">=20"));
        QCOMPARE(rules.first().triggerConditionRelation, TriggerConditionRelation::And);
        QCOMPARE(rules.first().triggerFeedback, TriggerFeedback::Popup);
        QCOMPARE(rules.first().postTriggerAction, PostTriggerAction::Jump);
        const auto condition = parseTriggerCondition(rules.first().triggerCondition1.expression);
        QVERIFY(condition.has_value());
        QVERIFY(evaluateTriggerCondition(*condition, 20));
        QVERIFY(!evaluateTriggerCondition(*condition, 19));
    }

    void colorRuleActionsWriteStableIdsAndReadHistoricalLabels()
    {
        struct Case {
            TriggerFeedback feedback;
            PostTriggerAction action;
            QString feedbackId;
            QString actionId;
            QString oldFeedback;
            QString oldAction;
        };
        const Case cases[]{
            {TriggerFeedback::None, PostTriggerAction::Loop, QStringLiteral("none"),
             QStringLiteral("loop"), QStringLiteral("无"), QStringLiteral("正向循环")},
            {TriggerFeedback::Audio, PostTriggerAction::ReverseWait, QStringLiteral("audio"),
             QStringLiteral("reverse_wait"), QStringLiteral("播放音频"), QStringLiteral("反向等待")},
            {TriggerFeedback::Popup, PostTriggerAction::Jump, QStringLiteral("popup"),
             QStringLiteral("jump"), QStringLiteral("弹窗"), QStringLiteral("切换至另一状态")},
        };
        for (const auto& entry : cases) {
            ColorRule rule;
            rule.number = 1;
            rule.triggerFeedback = entry.feedback;
            rule.triggerFeedbackAudio = QStringLiteral("alarm.wav");
            rule.postTriggerAction = entry.action;
            rule.jumpToRule = 2;
            auto json = colorRuleToJson(rule);
            QCOMPARE(json.value(QStringLiteral("triggerFeedbackType")).toString(), entry.feedbackId);
            QCOMPARE(json.value(QStringLiteral("postTriggerAction")).toString(), entry.actionId);
            QCOMPARE(parseColorRules(QJsonArray{json}, nullptr), QList<ColorRule>{rule});

            json.insert(QStringLiteral("triggerFeedbackType"), entry.oldFeedback);
            json.insert(QStringLiteral("postTriggerAction"), entry.oldAction);
            QCOMPARE(parseColorRules(QJsonArray{json}, nullptr), QList<ColorRule>{rule});
        }
    }

    void colorRuleActionFieldsKeepLegacyPrecedenceAndUnknownDefaults()
    {
        QJsonObject json{{QStringLiteral("number"), 1},
                         {QStringLiteral("triggerFeedback"), QStringLiteral("弹窗")},
                         {QStringLiteral("conditionLimit"), QStringLiteral("跳转至另一状态")}};
        const auto check = [&json](const QString& feedback, const QString& action,
                                    TriggerFeedback expectedFeedback, PostTriggerAction expectedAction) {
            json.insert(QStringLiteral("triggerFeedbackType"), feedback);
            json.insert(QStringLiteral("postTriggerAction"), action);
            const auto rules = parseColorRules(QJsonArray{json}, nullptr);
            QCOMPARE(rules.size(), 1);
            QCOMPARE(rules.first().triggerFeedback, expectedFeedback);
            QCOMPARE(rules.first().postTriggerAction, expectedAction);
        };
        check({}, {}, TriggerFeedback::Popup, PostTriggerAction::Jump);
        check(QStringLiteral("audio"), QStringLiteral("reverse_wait"),
              TriggerFeedback::Audio, PostTriggerAction::ReverseWait);
        check(QStringLiteral("unknown"), QStringLiteral("unknown"),
              TriggerFeedback::None, PostTriggerAction::Loop);
    }

    void colorRuleRelationRoundTripsAndDefaultsToAnd()
    {
        ColorRule rule;
        rule.number = 1;
        for (const auto relation : {TriggerConditionRelation::And, TriggerConditionRelation::Or}) {
            rule.triggerConditionRelation = relation;
            const auto json = colorRuleToJson(rule);
            QCOMPARE(json.value(QStringLiteral("triggerConditionRelation")).toString(),
                     relation == TriggerConditionRelation::Or ? QStringLiteral("or") : QStringLiteral("and"));
            QCOMPARE(parseColorRules(QJsonArray{json}, nullptr).first(), rule);
        }
        auto json = colorRuleToJson(rule);
        json.remove(QStringLiteral("triggerConditionRelation"));
        QCOMPARE(parseColorRules(QJsonArray{json}, nullptr).first().triggerConditionRelation,
                 TriggerConditionRelation::And);
        for (const auto value : {QJsonValue(QStringLiteral("invalid")), QJsonValue(1), QJsonValue()}) {
            json.insert(QStringLiteral("triggerConditionRelation"), value);
            QCOMPARE(parseColorRules(QJsonArray{json}, nullptr).first().triggerConditionRelation,
                     TriggerConditionRelation::And);
        }
    }

    void regionAndPartitionSchemasRoundTripIndependently()
    {
        const QList<RegionPreset> presets{
            {QStringLiteral("region"), QRect(-5, 10, 100, 200), 1500},
            {QStringLiteral("expanded"), QRect(50, 40, 80, 20), 2000, {}, QMargins(8, 12, 18, 2)}};
        const auto json = regionPresetsSectionToJson(presets);
        QCOMPARE(parseRegionPresets(json.value(QStringLiteral("regionPresets")).toArray()),
                 presets);
        PagePartitionConfig partition;
        partition.visible = false;
        partition.lines.append({QStringLiteral("line"), QPoint(-100, 5), QPoint(200, 5),
                                QColor(Qt::red), 4, QStringLiteral("note")});
        const auto restored = parsePagePartitionConfig(pagePartitionConfigToJson(partition));
        QVERIFY(restored == partition);
    }
};
QTEST_GUILESS_MAIN(ConfigModulesTest)
#include "config_modules_test.moc"
