#include <QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "config/app_config.h"
#include "features/color_rule/color_rule_actions.h"
#include "features/color_rule/logic_binding_plan.h"

class AppConfigTest final : public QObject {
    Q_OBJECT

private slots:
    void legacySectionsAcquireStableReferencesOnlyOnSave()
    {
        QTemporaryDir directory;
        const auto write = [&](const QString& name, const QByteArray& bytes) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        const QByteArray regions = R"({"regionPresets":[{"name":"Area","width":20,"height":10}]})";
        QVERIFY(write("regionPresets.json", regions));
        QVERIFY(write("colorRules.json", R"({
            "schemaVersion":1,
            "colorRules":[{"number":1,"targetReplicaId":"region-preset:Area",
                "triggerFeedbackType":"future-sound","postTriggerAction":"future-step",
                "windowConditions":[{"pixel":"red","expression":">=1","replicaId":"region-preset:Area"}]}],
            "logicBindings":[{"id":"b","ruleNumber":1,"windowIds":{"region-preset:Area":"old-window"}}]
        })"));
        QVERIFY(write("preset1.json", R"({
            "hasConfig":true,"replicas":[{"id":"old-window","regionPresetName":"Area",
                "capturedRegion":{"x":4,"y":3,"width":17,"height":9}},
                {"id":"ordinary","regionPresetName":"AREA"}],
            "logicBindings":[{"id":"b","ruleNumber":1,"windowIds":{"region-preset:Area":"old-window"}}]
        })"));
        JsonConfigStore store(directory.path());
        QString error;
        AppConfig config, again;
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QVERIFY2(store.load(again, &error), qPrintable(error));
        QCOMPARE(config.regionPresets.size(), 1);
        const auto id = config.regionPresets.first().id;
        QVERIFY(!id.isEmpty());
        QCOMPARE(again.regionPresets, config.regionPresets);
        const auto key = logicRegionPresetId(config.regionPresets.first());
        QCOMPARE(config.colorRules.first().targetReplicaId, key);
        QCOMPARE(config.colorRules.first().windowConditions.first().replicaId, key);
        QCOMPARE(config.logicBindings.first().windowIds.value(key), QStringLiteral("old-window"));
        QVERIFY(config.presets[0].logicBindings.has_value());
        QCOMPARE(config.presets[0].logicBindings->first().windowIds.value(key), QStringLiteral("old-window"));
        QCOMPARE(config.presets[0].replicas.first().regionPresetId, id);
        QCOMPARE(config.replicas.first().regionPresetId, id);
        QCOMPARE(config.replicas.last().regionPresetId, id);
        QCOMPARE(config.replicas.last().regionPresetName, QStringLiteral("Area"));
        QCOMPARE(config.replicas.first().capturedRegion, QRect(4, 3, 17, 9));
        QCOMPARE(config.colorRules.first().triggerFeedback, TriggerFeedback::None);
        QCOMPARE(config.colorRules.first().postTriggerAction, PostTriggerAction::Loop);
        QFile file(directory.filePath("regionPresets.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), regions);
        file.close();
        QVERIFY2(store.save(config, &error), qPrintable(error));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonDocument::fromJson(file.readAll()).object().value("schemaVersion").toInt(), 2);
        file.close();
        QVERIFY2(store.load(again, &error), qPrintable(error));
        QCOMPARE(again.regionPresets.first().id, id);
        QCOMPARE(again.colorRules.first().unknownFeedbackId, QStringLiteral("future-sound"));
        QCOMPARE(again.colorRules.first().unknownPostActionId, QStringLiteral("future-step"));
        again.colorRules.first().triggerFeedback = TriggerFeedback::Popup;
        again.colorRules.first().postTriggerAction = PostTriggerAction::Jump;
        QVERIFY2(store.save(again, &error), qPrintable(error));
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.colorRules.first().triggerFeedback, TriggerFeedback::Popup);
        QCOMPARE(config.colorRules.first().postTriggerAction, PostTriggerAction::Jump);
        QVERIFY(config.colorRules.first().unknownFeedbackId.isEmpty());
        QVERIFY(config.colorRules.first().unknownPostActionId.isEmpty());
    }

    void invalidVersionsAndIdentitiesRejectTheWholeBatch()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        config.regionPresets = {{"Keep", QRect(0, 0, 20, 10)}};
        const auto original = config.regionPresets;
        QString error;
        const QList<QByteArray> invalid{
            R"({"schemaVersion":3})", R"({"schemaVersion":"2"})", R"({"schemaVersion":1.5})",
            R"({"schemaVersion":2,"hasConfig":false,"replicas":[],
                "regionPresets":[{"name":"A","width":1,"height":1}]})",
            R"({"schemaVersion":2,"hasConfig":false,"replicas":[],
                "regionPresets":[{"id":"same","name":"A","width":1,"height":1},
                                 {"id":"same","name":"B","width":1,"height":1}]})"
        };
        for (const auto& bytes : invalid) {
            QFile file(directory.filePath("preset3.json"));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(bytes), bytes.size());
            file.close();
            QVERIFY(!store.load(config, &error));
            QVERIFY(!error.isEmpty());
            QCOMPARE(config.regionPresets, original);
            QVERIFY(!store.save(config, &error));
            QVERIFY(!QFile::exists(directory.filePath("regionPresets.json")));
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), bytes);
        }
        QTemporaryDir clean;
        config.regionPresets.append(original.first());
        config.regionPresets.last().name = "Other";
        QVERIFY(!JsonConfigStore(clean.path()).save(config, &error));
        QVERIFY(!QFile::exists(clean.filePath("regionPresets.json")));
    }

    void malformedCurrentSectionIsNeverOverwritten_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("body");
        QTest::addColumn<QString>("field");
        const auto bad = [](const char* row, const char* name, const char* body, const char* field) {
            QTest::newRow(row) << QString::fromLatin1(name) << QByteArray(body) << QString::fromLatin1(field);
        };
        bad("wrong-section", "regionPresets.json", R"({"replicas":[]})", "regionPresets");
        bad("empty-name", "regionPresets.json",
            R"({"regionPresets":[{"id":"a","name":" ","width":1,"height":2}]})", "regionPresets[0].name");
        bad("empty-area", "regionPresets.json",
            R"({"regionPresets":[{"id":"a","name":"A","width":0,"height":2}]})", "regionPresets[0].width");
        bad("color-list", "regionPresets.json", R"({"regionPresets":[],"colorTolerances":{}})", "colorTolerances");
        bad("rules-object", "colorRules.json", R"({"colorRules":{}})", "colorRules");
        bad("rule-number", "colorRules.json", R"({"colorRules":[{"number":1.5}]})", "colorRules[0].number");
        bad("duplicate-rule", "colorRules.json",
            R"({"colorRules":[{"number":1},{"number":1}]})", "colorRules[1].number");
        bad("rule-condition", "colorRules.json",
            R"({"colorRules":[{"number":1,"windowConditions":[{"expression":false}]}]})",
            "colorRules[0].windowConditions[0].expression");
        bad("binding-reference", "colorRules.json",
            R"({"colorRules":[],"logicBindings":[{"id":"b","ruleNumber":0}]})", "logicBindings[0].ruleNumber");
        bad("binding-map", "colorRules.json",
            R"({"colorRules":[],"logicBindings":[{"id":"b","ruleNumber":1,"windowIds":{"a":7}}]})",
            "logicBindings[0].windowIds.a");
        bad("point", "pagePartition.json",
            R"({"lines":[{"id":"l","start":[1,"2"],"end":[3,2]}]})", "lines[0].start[1]");
        bad("zero-length", "pagePartition.json",
            R"({"lines":[{"id":"l","start":[1,2],"end":[1,2]}]})", "lines[0].end");
        bad("missing-id", "replicas.json", R"({"replicas":[{}]})", "replicas[0].id");
        bad("duplicate-window", "replicas.json", R"({"replicas":[{"id":"a"},{"id":"a"}]})", "replicas[1].id");
        bad("custom-region", "replicas.json",
            R"({"replicas":[{"id":"a","customRegion":"false"}]})", "replicas[0].customRegion");
        bad("global-option", "replicas.json", R"({"replicas":[],"keepInTray":1})", "keepInTray");
        bad("group-member", "replicas.json",
            R"({"replicas":[],"cycleGroups":[{"members":[null]}]})", "cycleGroups[0].members[0]");
        bad("preset-flag", "preset1.json", R"({"hasConfig":"true","replicas":[]})", "hasConfig");
        bad("preset-binding-list", "preset2.json",
            R"({"hasConfig":true,"replicas":[],"logicBindings":null})", "logicBindings");
        bad("preset-replica", "preset3.json", R"({"hasConfig":true,"replicas":[false]})", "replicas[0]");
        bad("embedded-region", "preset3.json",
            R"({"hasConfig":false,"replicas":[],"regionPresets":[{"name":"A"}]})", "regionPresets[0].id");
    }

    void malformedCurrentSectionIsNeverOverwritten()
    {
        QFETCH(QString, name);
        QFETCH(QByteArray, body);
        QFETCH(QString, field);
        QTemporaryDir directory;
        auto object = QJsonDocument::fromJson(body).object();
        QVERIFY(!object.isEmpty());
        object.insert("schemaVersion", 2);
        const auto bytes = QJsonDocument(object).toJson();
        QFile file(directory.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();

        JsonConfigStore store(directory.path());
        AppConfig current;
        current.nextColorRuleNumber = 99;
        QString error;
        QVERIFY(!store.load(current, &error));
        QVERIFY2(error.contains(name) && error.contains(field), qPrintable(error));
        QCOMPARE(current.nextColorRuleNumber, 99);
        QVERIFY(!store.save(current, &error));
        QVERIFY2(error.contains(name) && error.contains(field), qPrintable(error));
        QCOMPARE(QDir(directory.path()).entryList(QDir::Files | QDir::Hidden), QStringList{name});
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), bytes);
    }

    void invalidNewSectionDoesNotPublishAnyChanges()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        config.nextColorRuleNumber = 99;
        auto& preset = config.presets.back();
        preset.hasConfig = true;
        const ReplicaConfig same;
        preset.replicas = {same, same};
        QVERIFY(!store.save(config, &error));
        QVERIFY2(error.contains("preset3.json") && error.contains("replicas[1].id"), qPrintable(error));
        QVERIFY(!QFileInfo::exists(directory.filePath(".config-transaction.json")));
        AppConfig restored;
        QVERIFY2(store.load(restored, &error), qPrintable(error));
        QCOMPARE(restored.nextColorRuleNumber, 1);
        QVERIFY(!restored.presets.back().hasConfig);
    }

    void currentSectionsAllowDefaultsAndUnresolvedReferences()
    {
        QTemporaryDir directory;
        const auto write = [&](const QString& name, const QByteArray& bytes) {
            QFile file(directory.filePath(name));
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        QVERIFY(write("replicas.json", R"({"schemaVersion":2,"replicas":[{"id":"w","capturedRegion":{},
            "regionPresetId":"missing"}],"futureOption":true})"));
        QVERIFY(write("colorRules.json", R"({"schemaVersion":2,
            "colorRules":[{"number":7,"postTriggerAction":"future-step","triggerCondition1":{}}],
            "logicBindings":[{"id":"b","ruleNumber":91,"windowIds":{"missing":"absent"}}]})"));
        QVERIFY(write("preset2.json", R"({"schemaVersion":2,"hasConfig":true,"replicas":[{"id":"w"}]})"));
        JsonConfigStore store(directory.path());
        AppConfig config;
        QString error;
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QVERIFY2(store.save(config, &error), qPrintable(error));
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.replicas.first().regionPresetId, QStringLiteral("missing"));
        QCOMPARE(config.colorRules.first().unknownPostActionId, QStringLiteral("future-step"));
        QCOMPARE(config.logicBindings.first().windowIds.value("missing"), QStringLiteral("absent"));
        QVERIFY(!config.presets[1].logicBindings.has_value());
    }

    void retiredAdvancedLogicConfigurationIsIgnored()
    {
        QTemporaryDir directory;
        QFile retired(directory.filePath(QStringLiteral("advancedLogic.json")));
        QVERIFY(retired.open(QIODevice::WriteOnly));
        const QByteArray obsolete("{broken retired configuration");
        retired.write(obsolete);
        retired.close();
        JsonConfigStore store(directory.path());
        AppConfig config;
        QString error;
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QVERIFY2(store.save(config, &error), qPrintable(error));
        QVERIFY(retired.open(QIODevice::ReadOnly));
        QCOMPARE(retired.readAll(), obsolete);
    }

    void statisticsColorsAndRuleToleranceRoundTripInReplicasAndPresets()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig expected;
        ReplicaConfig replica;
        replica.statisticsColors = {{QStringLiteral("蓝色")}, {QStringLiteral("#abcdef"), 15}};
        expected.replicas.append(replica);
        expected.presets[0].hasConfig = true;
        expected.presets[0].replicas = expected.replicas;
        ColorRule rule;
        rule.number = 1;
        rule.triggerCondition1 = {QStringLiteral("#abcdef"), QStringLiteral(">=2"), 15};
        rule.triggerCondition2 = {QStringLiteral("蓝色"), QStringLiteral("<10"), 0};
        rule.triggerConditionRelation = TriggerConditionRelation::Or;
        rule.triggerLimitSeconds = 90;
        rule.triggerLimitCount = 3;
        expected.colorRules.append(rule);
        QString error;
        QVERIFY2(store.save(expected, &error), qPrintable(error));
        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QCOMPARE(actual.replicas, expected.replicas);
        QCOMPARE(actual.presets[0], expected.presets[0]);
        QCOMPARE(actual.colorRules, expected.colorRules);
    }

    void legacyAndInvalidStatisticsColorsUseRedWhiteBlueDefaults()
    {
        QTemporaryDir directory;
        QFile file(directory.filePath(QStringLiteral("replicas.json")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"replicas":[{}, {"statisticsColors":[]},
            {"statisticsColors":[{"color":"bad"}]}]})");
        file.close();
        AppConfig config;
        QString error;
        QVERIFY2(JsonConfigStore(directory.path()).load(config, &error), qPrintable(error));
        QCOMPARE(config.replicas.size(), 3);
        for (const auto& replica : config.replicas) {
            QVERIFY(replica.statisticsColors == defaultPixelColorTargets());
        }
    }

    void saveRejectsCorruptLaterSectionBeforeWritingAnyOtherFile()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        QFile intact(directory.filePath(QStringLiteral("regionPresets.json")));
        QVERIFY(intact.open(QIODevice::ReadOnly));
        const auto before = intact.readAll();
        intact.close();
        QFile corrupt(directory.filePath(QStringLiteral("preset3.json")));
        QVERIFY(corrupt.open(QIODevice::WriteOnly | QIODevice::Truncate));
        const QByteArray broken("{broken");
        QCOMPARE(corrupt.write(broken), broken.size());
        corrupt.close();
        config.regionPresets.append({QStringLiteral("new"), QRect(1, 1, 20, 20), 1000});
        QVERIFY(!store.save(config, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(intact.open(QIODevice::ReadOnly));
        QCOMPARE(intact.readAll(), before);
        QVERIFY(corrupt.open(QIODevice::ReadOnly));
        QCOMPARE(corrupt.readAll(), broken);
    }
    void savingGeometryDoesNotRewriteUnchangedSections()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        config.replicas.append(ReplicaConfig{});
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        QFile rules(directory.filePath(QStringLiteral("colorRules.json")));
        QVERIFY(rules.open(QIODevice::ReadWrite));
        QVERIFY(rules.setFileTime(QDateTime(QDate(2000, 1, 1), QTime(0, 0)), QFileDevice::FileModificationTime));
        const auto originalTime = QFileInfo(rules).lastModified();
        rules.close();
        config.replicas.first().position = QPoint(123, 456);
        QVERIFY2(store.save(config, &error), qPrintable(error));
        QCOMPARE(QFileInfo(rules).lastModified(), originalTime);
        AppConfig actual;
        QVERIFY(store.load(actual, &error));
        QCOMPARE(actual.replicas.first().position, QPoint(123, 456));
    }
    void pagePartitionConfigRoundTripsWithNegativeCoordinates()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        AppConfig expected;
        expected.pagePartition.defaultColor = QColor(QStringLiteral("#123456"));
        expected.pagePartition.selectedColor = QColor(QStringLiteral("#ff00aa"));
        expected.pagePartition.defaultWidth = 5;
        expected.pagePartition.visible = false;
        expected.pagePartition.lines.append({
            QStringLiteral("partition-1"), QPoint(-1920, 120), QPoint(-200, 120),
            QColor(QStringLiteral("#11bbdd")), 4, QStringLiteral("左屏顶部")});

        QString error;
        QVERIFY2(store.save(expected, &error), qPrintable(error));
        QVERIFY(QFileInfo::exists(
            directory.filePath(QStringLiteral("pagePartition.json"))));

        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QCOMPARE(actual.pagePartition, expected.pagePartition);
    }

    void savesAndLoadsReplicaConfigs()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);

        AppConfig expected;
        expected.replicas.append({
            QStringLiteral("EVE Online - Alpha"),
            QRect(120, 80, 640, 480),
            1500,
            {1, 2},
            true,
            2,
            false,
            false,
            QPoint(300, 200),
            QSize(720, 480),
            QColor(255, 0, 0),
            QColor(0, 0, 255),
        });

        QString error;
        QVERIFY2(store.save(expected, &error), qPrintable(error));

        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QCOMPARE(actual.replicas, expected.replicas);
    }

    void savesAndLoadsPresetSlots()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);

        AppConfig expected;
        expected.presets[0].name = QStringLiteral("PVE");
        expected.presets[0].hasConfig = true;
        expected.presets[0].replicas.append({
            QStringLiteral("EVE - Alpha"),
            QRect{},
            1500,
            {0, 0},
            false,
            1,
            true,
            false,
            QPoint(10, 10),
            QSize(360, 240),
            QColor(46, 204, 64),
            QColor(41, 121, 255),
        });
        expected.presets[1].name = QStringLiteral("PVP");
        expected.presets[1].hasConfig = false;
        expected.defaultPresetSlot = 1;

        QString error;
        QVERIFY2(store.save(expected, &error), qPrintable(error));

        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QCOMPARE(actual.presets, expected.presets);
        QCOMPARE(actual.defaultPresetSlot, 1);
    }

    void presetFilesOnlyStoreReplicaConfiguration()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());

        AppConfig config;
        config.regionPresets.append({QStringLiteral("全局区域"), QRect(1, 2, 30, 40)});
        config.colorRules.append({
            1, QStringLiteral("全局规则"), QStringLiteral("红色"), QStringLiteral(">=20"),
            TriggerFeedback::None, QString{}, PostTriggerAction::Loop});
        config.presets[0].name = QStringLiteral("首页预设");
        config.presets[0].hasConfig = true;

        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        QFile file(directory.filePath(QStringLiteral("preset1.json")));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray json = file.readAll();
        QVERIFY(!json.contains("regionPresets"));
        QVERIFY(!json.contains("colorRules"));
        QVERIFY(!json.contains("nextColorRuleNumber"));
        QVERIFY(json.contains("replicas"));
    }

    void savesSplitSectionFilesInCacheDirectory()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.regionPresets.append({QStringLiteral("总览"), QRect(1, 2, 30, 40)});
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        QVERIFY(QFileInfo::exists(path + QStringLiteral("/regionPresets.json")));
        QVERIFY(QFileInfo::exists(path + QStringLiteral("/colorRules.json")));
        QVERIFY(QFileInfo::exists(path + QStringLiteral("/replicas.json")));
        QVERIFY(QFileInfo::exists(path + QStringLiteral("/preset1.json")));
        QVERIFY(QFileInfo::exists(path + QStringLiteral("/preset2.json")));
        QVERIFY(QFileInfo::exists(path + QStringLiteral("/preset3.json")));
    }

    void loadsLegacyGlobalSectionsEmbeddedInPresetFile()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        QFile file(path + QStringLiteral("/preset1.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write(R"json({
            "colorRules": [{
                "number": 7,
                "note": "旧规则",
                "triggerPixel": "红色",
                "triggerCondition": ">=20",
                "triggerFeedback": "弹窗",
                "conditionLimit": "跳转至状态"
            }],
            "hasConfig": true,
            "name": "旧预设",
            "nextColorRuleNumber": 8,
            "regionPresets": [{
                "name": "旧区域",
                "x": 1,
                "y": 2,
                "width": 30,
                "height": 40
            }],
            "replicas": []
        })json") > 0);
        file.close();

        JsonConfigStore store(path);
        AppConfig config;
        QString error;
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.regionPresets.size(), 1);
        QCOMPARE(config.regionPresets.first().name, QStringLiteral("旧区域"));
        QCOMPARE(config.colorRules.size(), 1);
        QCOMPARE(config.colorRules.first().number, 7);
        QCOMPARE(config.colorRules.first().triggerFeedback, TriggerFeedback::Popup);
        QCOMPARE(config.colorRules.first().postTriggerAction, PostTriggerAction::Jump);
        QCOMPARE(config.nextColorRuleNumber, 8);
        QCOMPARE(config.presets[0].name, QStringLiteral("旧预设"));

        QVERIFY2(store.save(config, &error), qPrintable(error));
        QFile rulesFile(directory.filePath(QStringLiteral("colorRules.json")));
        QVERIFY(rulesFile.open(QIODevice::ReadOnly));
        const auto rules = QJsonDocument::fromJson(rulesFile.readAll()).object()
            .value(QStringLiteral("colorRules")).toArray();
        QCOMPARE(rules.size(), 1);
        const auto saved = rules.first().toObject();
        QCOMPARE(saved.value(QStringLiteral("triggerFeedbackType")).toString(), QStringLiteral("popup"));
        QCOMPARE(saved.value(QStringLiteral("postTriggerAction")).toString(), QStringLiteral("jump"));
        QVERIFY(!saved.contains(QStringLiteral("triggerFeedback")));
        QVERIFY(!saved.contains(QStringLiteral("conditionLimit")));
        AppConfig restored;
        QVERIFY2(store.load(restored, &error), qPrintable(error));
        QCOMPARE(restored.colorRules, config.colorRules);
    }

    void keepInTraySettingSurvivesJsonRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.keepInTray = true;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QVERIFY(actual.keepInTray);
    }

    void raiseReplicaOnClickDefaultsEnabledAndSurvivesJsonRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        QString error;

        AppConfig defaults;
        QVERIFY(defaults.raiseReplicaOnClick);
        defaults.raiseReplicaOnClick = false;
        QVERIFY2(store.save(defaults, &error), qPrintable(error));

        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QVERIFY(!actual.raiseReplicaOnClick);

        QFile file(directory.filePath(QStringLiteral("replicas.json")));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(file.write(R"json({})json") > 0);
        file.close();

        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QVERIFY(actual.raiseReplicaOnClick);
    }

    void colorTriggerSourceActivationDefaultsEnabledAndSurvivesJsonRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        QString error;

        AppConfig defaults;
        QVERIFY(defaults.activateSourceOnColorLogicTrigger);
        defaults.activateSourceOnColorLogicTrigger = false;
        QVERIFY2(store.save(defaults, &error), qPrintable(error));

        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QVERIFY(!actual.activateSourceOnColorLogicTrigger);

        QFile file(directory.filePath(QStringLiteral("replicas.json")));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(file.write(R"json({})json") > 0);
        file.close();

        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QVERIFY(actual.activateSourceOnColorLogicTrigger);
    }

    void automaticActivationCooldownDefaultsToFiveSecondsInJson()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        QString error;

        QVERIFY2(store.save(AppConfig{}, &error), qPrintable(error));

        QFile file(directory.filePath(QStringLiteral("replicas.json")));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto root = QJsonDocument::fromJson(file.readAll()).object();
        QCOMPARE(root.value(QStringLiteral("automaticActivationCooldownMs")).toInt(), 5000);
    }

    void automaticActivationCooldownRoundTripsAndRejectsInvalidValues()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        AppConfig expected;
        expected.automaticActivationCooldownMs = 7500;
        QString error;

        QVERIFY2(store.save(expected, &error), qPrintable(error));
        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QCOMPARE(actual.automaticActivationCooldownMs, 7500);

        QFile file(directory.filePath(QStringLiteral("replicas.json")));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(file.write(R"json({"automaticActivationCooldownMs":1234})json") > 0);
        file.close();

        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QCOMPARE(actual.automaticActivationCooldownMs, 5000);
    }

    void restoreWindowsWithGameSettingSurvivesJsonRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        AppConfig config;
        config.restoreWindowsWithGame = true;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QVERIFY(actual.restoreWindowsWithGame);
    }

    void savesAndLoadsRegionPresetsAndColorRules()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);

        AppConfig expected;
        expected.regionPresets.append({QStringLiteral("扫描窗口"), QRect(10, 20, 300, 180)});
        expected.regionPresets.append({QStringLiteral("阈值窗口"), QRect(5, 8, 100, 60), 1500});
        expected.colorRules.append({
            7,
            QStringLiteral("护盾告警"),
            QStringLiteral("红色"),
            QStringLiteral(">=20&<=80"),
            TriggerFeedback::Popup,
            QString{},
            PostTriggerAction::Jump,
        });

        QString error;
        QVERIFY2(store.save(expected, &error), qPrintable(error));

        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QCOMPARE(actual.regionPresets, expected.regionPresets);
        QCOMPARE(actual.colorRules, expected.colorRules);
    }

    void savesAndLoadsTwoOptionalColorRuleConditions()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());

        AppConfig expected;
        ColorRule rule;
        rule.number = 8;
        rule.note = QStringLiteral("双条件");
        rule.triggerCondition1 = {
            QStringLiteral("红色"), QStringLiteral(">=20")};
        rule.triggerCondition2 = {
            QStringLiteral("白色"), QStringLiteral("<=5")};
        expected.colorRules.append(rule);

        QString error;
        QVERIFY2(store.save(expected, &error), qPrintable(error));

        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QCOMPARE(actual.colorRules, expected.colorRules);
    }

    void missingFileLoadsAsEmptyConfiguration()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.filePath(QStringLiteral("missing-cache")));

        AppConfig config;
        config.regionPresets.append({QStringLiteral("旧数据"), QRect(1, 2, 3, 4)});
        QString error;

        QVERIFY2(store.load(config, &error), qPrintable(error));
        QVERIFY(config.regionPresets.isEmpty());
        QVERIFY(config.colorRules.isEmpty());
    }

    void legacyRegionPresetWithoutIntervalDefaultsToOneAndAHalfSeconds()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        QFile file(path + QStringLiteral("/regionPresets.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"regionPresets\":[{\"name\":\"旧预设\",\"x\":1,\"y\":2,\"width\":3,\"height\":4}]}");
        file.close();

        JsonConfigStore store(path);
        AppConfig config;
        QString error;
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.regionPresets.size(), 1);
        QCOMPARE(config.regionPresets.first().statisticsIntervalMs, kDefaultStatisticsIntervalMs);
    }

    void invalidRegionPresetIntervalFallsBackToOneAndAHalfSeconds()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        QFile file(path + QStringLiteral("/regionPresets.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"regionPresets\":[{\"name\":\"坏间隔\",\"x\":1,\"y\":2,\"width\":3,\"height\":4,"
                   "\"statisticsIntervalMs\":1234}]}");
        file.close();

        JsonConfigStore store(path);
        AppConfig config;
        QString error;
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.regionPresets.size(), 1);
        QCOMPARE(config.regionPresets.first().statisticsIntervalMs, kDefaultStatisticsIntervalMs);
    }

    void malformedJsonIsRejectedWithoutReplacingCurrentConfiguration()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        QFile file(path + QStringLiteral("/regionPresets.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("{ definitely not json"), qint64{21});
        file.close();

        JsonConfigStore store(path);
        AppConfig config;
        config.regionPresets.append({QStringLiteral("保留"), QRect(4, 5, 6, 7)});
        QString error;

        QVERIFY(!store.load(config, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(config.regionPresets.size(), 1);
        QCOMPARE(config.regionPresets.first().name, QStringLiteral("保留"));
    }

    void regionPresetCrudRejectsDuplicateNames()
    {
        AppConfig config;
        QVERIFY(addRegionPreset(config.regionPresets, {QStringLiteral("采矿"), QRect(1, 2, 30, 40)}));
        QVERIFY(!addRegionPreset(config.regionPresets, {QStringLiteral("采矿"), QRect(5, 6, 70, 80)}));
        QVERIFY(addRegionPreset(config.regionPresets, {QStringLiteral("战斗"), QRect(9, 10, 110, 120)}));

        QVERIFY(!renameRegionPreset(config, 1, QStringLiteral("采矿")));
        QVERIFY(renameRegionPreset(config, 1, QStringLiteral("PVP")));
        QCOMPARE(config.regionPresets[1].name, QStringLiteral("PVP"));

        QVERIFY(removeRegionPreset(config.regionPresets, 0));
        QCOMPARE(config.regionPresets.size(), 1);
        QCOMPARE(config.regionPresets.first().name, QStringLiteral("PVP"));
    }

    void colorRuleCrudAssignsStableIncreasingNumbers()
    {
        QList<ColorRule> rules;
        int nextNumber = 1;
        ColorRule first{
            0, QStringLiteral("A"), QStringLiteral("红色"), QStringLiteral(">=10"),
            TriggerFeedback::Popup, QString{}, PostTriggerAction::Loop};
        ColorRule second{
            0, QStringLiteral("B"), QStringLiteral("白色"), QStringLiteral("<5"),
            TriggerFeedback::None, QString{}, PostTriggerAction::Jump};

        QCOMPARE(addColorRule(rules, nextNumber, first), 1);
        QCOMPARE(addColorRule(rules, nextNumber, second), 2);
        QVERIFY(removeColorRule(rules, 1));
        QCOMPARE(addColorRule(rules, nextNumber, first), 3);

        second.note = QStringLiteral("已编辑");
        QVERIFY(updateColorRule(rules, 2, second));
        QCOMPARE(rules.first().number, 2);
        QCOMPARE(rules.first().note, QStringLiteral("已编辑"));
        QVERIFY(!updateColorRule(rules, 99, second));

        QVERIFY(removeColorRule(rules, 3));
        QCOMPARE(addColorRule(rules, nextNumber, first), 4);
        QCOMPARE(nextNumber, 5);
    }

    void nextColorRuleNumberSurvivesJsonRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        AppConfig config;
        ColorRule rule{0, QStringLiteral("A"), {}, {}, TriggerFeedback::None, {}, PostTriggerAction::Loop};
        QCOMPARE(addColorRule(config.colorRules, config.nextColorRuleNumber, rule), 1);
        QVERIFY(removeColorRule(config.colorRules, 1));
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        AppConfig loaded;
        QVERIFY2(store.load(loaded, &error), qPrintable(error));
        QCOMPARE(addColorRule(loaded.colorRules, loaded.nextColorRuleNumber, rule), 2);
    }

    void deletingMaximumColorRuleNumberIsNotReusedAfterJsonRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        AppConfig config;
        ColorRule rule{0, QStringLiteral("A"), {}, {}, TriggerFeedback::None, {}, PostTriggerAction::Loop};
        QCOMPARE(addColorRule(config.colorRules, config.nextColorRuleNumber, rule), 1);
        QCOMPARE(addColorRule(config.colorRules, config.nextColorRuleNumber, rule), 2);
        QCOMPARE(addColorRule(config.colorRules, config.nextColorRuleNumber, rule), 3);
        QVERIFY(removeColorRule(config.colorRules, 3));
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        QFile file(directory.path() + QStringLiteral("/colorRules.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll().contains("\"nextColorRuleNumber\": 4"));

        AppConfig loaded;
        QVERIFY2(store.load(loaded, &error), qPrintable(error));
        QCOMPARE(addColorRule(loaded.colorRules, loaded.nextColorRuleNumber, rule), 4);
    }

    void triggerConditionParsesSingleAndRangeBounds()
    {
        const auto none = parseTriggerCondition(QStringLiteral(""));
        QVERIFY(none.has_value());
        QVERIFY(none->isEmpty());

        const auto lower = parseTriggerCondition(QStringLiteral(">=20"));
        QVERIFY(lower.has_value());
        QCOMPARE(lower->lowerOperator, QStringLiteral(">="));
        QCOMPARE(lower->lowerValue, 20.0);
        QCOMPARE(lower->toString(), QStringLiteral(">=20"));

        const auto range = parseTriggerCondition(QStringLiteral(">15&<60"));
        QVERIFY(range.has_value());
        QCOMPARE(range->lowerOperator, QStringLiteral(">"));
        QCOMPARE(range->lowerValue, 15.0);
        QCOMPARE(range->upperOperator, QStringLiteral("<"));
        QCOMPARE(range->upperValue, 60.0);
        QCOMPARE(range->toString(), QStringLiteral(">15&<60"));

        const auto upperOnly = parseTriggerCondition(QStringLiteral("<=50"));
        QVERIFY(upperOnly.has_value());
        QVERIFY(upperOnly->lowerOperator.isEmpty());
        QCOMPARE(upperOnly->upperOperator, QStringLiteral("<="));
        QCOMPARE(upperOnly->upperValue, 50.0);
        QCOMPARE(upperOnly->toString(), QStringLiteral("<=50"));

        const auto chinese = parseTriggerCondition(QStringLiteral("≥20 且 ≤80"));
        QVERIFY(chinese.has_value());
        QCOMPARE(chinese->toString(), QStringLiteral(">=20&<=80"));

        const auto maxBound = parseTriggerCondition(
            QStringLiteral(">=%1").arg(kColorRulePixelValueMaximum));
        QVERIFY(maxBound.has_value());
        QCOMPARE(maxBound->lowerValue, static_cast<double>(kColorRulePixelValueMaximum));

        QVERIFY(!parseTriggerCondition(QStringLiteral("占比 ≥ 20%")).has_value());
        QVERIFY(!parseTriggerCondition(QStringLiteral(">10&<30&<50")).has_value());
        QVERIFY(!parseTriggerCondition(QStringLiteral(">=5001")).has_value());
        QVERIFY(!parseTriggerCondition(QStringLiteral(">5001&<6000")).has_value());
    }

    void feedbackAndActionNamesRoundTrip()
    {
        const auto& feedback = triggerFeedbackOptions();
        QCOMPARE(feedback.size(), 3);
        QCOMPARE(feedback[0].value, TriggerFeedback::None);
        QCOMPARE(feedback[1].value, TriggerFeedback::Popup);
        QCOMPARE(feedback[2].value, TriggerFeedback::Audio);
        const auto& actions = postTriggerActionOptions();
        QCOMPARE(actions.size(), 3);
        QCOMPARE(actions[0].value, PostTriggerAction::Loop);
        QCOMPARE(actions[1].value, PostTriggerAction::ReverseWait);
        QCOMPARE(actions[2].value, PostTriggerAction::Jump);
        QCOMPARE(postTriggerActionHelp(PostTriggerAction::Loop),
            QStringLiteral("正向循环：条件持续满足时，在完成反馈后继续检测并触发。"));
        QCOMPARE(postTriggerActionHelp(PostTriggerAction::ReverseWait),
            QStringLiteral("反向等待：本次反馈完成后停止闪烁，恢复常驻边框色；等待条件解除，再满足时重新触发。"));
        QCOMPARE(postTriggerActionHelp(PostTriggerAction::Jump),
            QStringLiteral("切换至另一状态：触发并完成反馈后，停用当前逻辑，启用关联的图色逻辑。"));
        QVERIFY(triggerFeedbackFromName(QStringLiteral("none")) == TriggerFeedback::None);
        QVERIFY(triggerFeedbackFromName(QStringLiteral("无")) == TriggerFeedback::None);
        QVERIFY(postTriggerActionFromName(QStringLiteral("loop")) == PostTriggerAction::Loop);
        QVERIFY(!postTriggerActionFromName(QStringLiteral("unknown")).has_value());
        QCOMPARE(triggerFeedbackName(TriggerFeedback::None), QStringLiteral("无"));
        QCOMPARE(triggerFeedbackName(TriggerFeedback::Popup), QStringLiteral("弹窗"));
        QCOMPARE(triggerFeedbackName(TriggerFeedback::Audio), QStringLiteral("播放音频"));
        QCOMPARE(
            triggerFeedbackFromName(QStringLiteral("播放音频")).value_or(TriggerFeedback::None),
            TriggerFeedback::Audio);
        QVERIFY(!triggerFeedbackFromName(QStringLiteral("声音")).has_value());
        QCOMPARE(postTriggerActionName(PostTriggerAction::Loop), QStringLiteral("正向循环"));
        QCOMPARE(postTriggerActionName(PostTriggerAction::Jump), QStringLiteral("切换至另一状态"));
        QCOMPARE(postTriggerActionName(PostTriggerAction::ReverseWait), QStringLiteral("反向等待"));
        QCOMPARE(postTriggerActionFromName(QStringLiteral("切换至另一状态")).value_or(PostTriggerAction::Loop),
            PostTriggerAction::Jump);
        QCOMPARE(
            postTriggerActionFromName(QStringLiteral("跳转至另一状态")).value_or(PostTriggerAction::Loop),
            PostTriggerAction::Jump);
        QCOMPARE(
            postTriggerActionFromName(QStringLiteral("跳转至状态")).value_or(PostTriggerAction::Loop),
            PostTriggerAction::Jump);
        QCOMPARE(
            postTriggerActionFromName(QStringLiteral("正向循环")).value_or(PostTriggerAction::Jump),
            PostTriggerAction::Loop);
        QCOMPARE(
            postTriggerActionFromName(QStringLiteral("恢复原状态")).value_or(PostTriggerAction::Jump),
            PostTriggerAction::Loop);
        QCOMPARE(
            postTriggerActionFromName(QStringLiteral("反向等待")).value_or(PostTriggerAction::Jump),
            PostTriggerAction::ReverseWait);
    }

    void disjointBoundsParseEvaluateAndPersist()
    {
        const auto outside = parseTriggerCondition(QStringLiteral("<10 或 >100"));
        QVERIFY(outside);
        QCOMPARE(outside->relation, TriggerConditionRelation::Or);
        QCOMPARE(outside->toString(), QStringLiteral(">100|<10"));
        for (double value : {0.0, 9.0, 101.0}) { QVERIFY(evaluateTriggerCondition(*outside, value)); }
        for (double value : {10.0, 50.0, 100.0}) { QVERIFY(!evaluateTriggerCondition(*outside, value)); }
        QCOMPARE(parseTriggerCondition(outside->toString()).value(), outside.value());
        QCOMPARE(parseTriggerCondition(QStringLiteral(">=100||<=10"))->relation, TriggerConditionRelation::Or);
        const auto inclusive = parseTriggerCondition(QStringLiteral(">=100|<=10"));
        QVERIFY(evaluateTriggerCondition(*inclusive, 10)); QVERIFY(evaluateTriggerCondition(*inclusive, 100));
        const auto single = parseTriggerCondition(QStringLiteral("<10")).value();
        auto singleOr = single; singleOr.relation = TriggerConditionRelation::Or;
        QVERIFY(!evaluateTriggerCondition(singleOr, 50));
        QVERIFY(!parseTriggerCondition(QStringLiteral("<10|<100")));
        QVERIFY(!parseTriggerCondition(QStringLiteral(">100|<10&>50")));
        QTemporaryDir directory;
        AppConfig config;
        ColorRule rule; rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), outside->toString(), -1, "A"}};
        config.colorRules = {rule};
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        AppConfig restored; QVERIFY2(store.load(restored, &error), qPrintable(error));
        QCOMPARE(restored.colorRules.first().windowConditions, rule.windowConditions);
    }

    void evaluateTriggerConditionAppliesBounds()
    {
        QVERIFY(evaluateTriggerCondition(*parseTriggerCondition(QStringLiteral(">=50")), 60.0));
        QVERIFY(!evaluateTriggerCondition(*parseTriggerCondition(QStringLiteral(">=50")), 40.0));
        QVERIFY(evaluateTriggerCondition(*parseTriggerCondition(QStringLiteral(">15&<60")), 30.0));
        QVERIFY(!evaluateTriggerCondition(*parseTriggerCondition(QStringLiteral(">15&<60")), 70.0));
        QVERIFY(!evaluateTriggerCondition(*parseTriggerCondition(QStringLiteral(">15&<60")), 15.0));
        QVERIFY(evaluateTriggerCondition(*parseTriggerCondition(QStringLiteral("<=20")), 20.0));
        QVERIFY(!evaluateTriggerCondition(*parseTriggerCondition(QStringLiteral("<=20")), 21.0));
        QVERIFY(!evaluateTriggerCondition(TriggerCondition{}, 50.0));
    }

    void legacyColorRuleFieldsAreMigratedOnLoad()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        QFile file(path + QStringLiteral("/colorRules.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"colorRules\":[{\"number\":5,\"note\":\"旧规则\",\"triggerPixel\":\"红色\","
                   "\"triggerCondition\":\">=20\",\"triggerFeedback\":\"弹窗\","
                   "\"conditionLimit\":\"跳转至状态\"}]}");
        file.close();

        JsonConfigStore store(path);
        AppConfig config;
        QString error;
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.colorRules.size(), 1);
        const auto& rule = config.colorRules.first();
        QCOMPARE(rule.number, 5);
        QCOMPARE(rule.triggerLimitCount, 0);
        QCOMPARE(rule.triggerLimitSeconds, 60);
        QCOMPARE(rule.triggerCondition1.pixel, QStringLiteral("红色"));
        QCOMPARE(rule.triggerCondition1.expression, QStringLiteral(">=20"));
        QVERIFY(rule.triggerCondition2.isEmpty());
        QCOMPARE(rule.triggerFeedback, TriggerFeedback::Popup);
        QCOMPARE(rule.postTriggerAction, PostTriggerAction::Jump);
    }
};

QTEST_MAIN(AppConfigTest)

#include "app_config_test.moc"
