#include <QtTest>

#include "features/replica/replica_sync_plan.h"
#include "features/replica/replica_workspace.h"

class ReplicaWorkspaceTest final : public QObject {
    Q_OBJECT

private slots:
    void syncTargetsKeepTheFirstEntryPerHandle()
    {
        const WindowInfo source{10, QStringLiteral("EVE - Alpha")};
        const WindowInfo first{20, source.title};
        const WindowInfo duplicate{20, QStringLiteral("Duplicate")};
        const WindowInfo second{30, source.title};
        const QList<WindowInfo> expected{first, second};

        QCOMPARE(replicaSyncTargets(source.hwnd, {source, first, duplicate, second}), expected);
    }

    void syncPlanCopiesLiveRegionsAndClosesOnlyTargetReplicas()
    {
        ReplicaConfig first;
        first.id = QStringLiteral("first");
        first.statisticsIntervalMs = 3000;
        first.visible = false;
        first.capturedRegion = QRect(1, 2, 3, 4);
        ReplicaConfig second = first;
        second.id = QStringLiteral("second");
        second.collapsed = true;
        const QRect liveRegion(10, 20, 30, 40);
        const WindowInfo target{20, QStringLiteral("EVE - Target")};
        const QList<ReplicaSyncEntry> entries{
            {2, 20, {}, std::nullopt}, {7, 10, first, liveRegion},
            {9, 30, {}, std::nullopt}, {4, 10, second, std::nullopt},
            {6, 20, {}, std::nullopt},
        };

        const auto plan = planReplicaSync(entries, 10, target);
        const QList<ReplicaId> expectedClosures{2, 6};
        QCOMPARE(plan.replicasToClose, expectedClosures);
        auto expectedFirst = first;
        expectedFirst.sourceTitle = target.title;
        expectedFirst.capturedRegion = liveRegion;
        auto expectedSecond = second;
        expectedSecond.sourceTitle = target.title;
        expectedSecond.capturedRegion = {};
        const QList<ReplicaConfig> expectedCopies{expectedFirst, expectedSecond};
        QCOMPARE(plan.replicasToCreate, expectedCopies);

        const auto emptySource = planReplicaSync(entries, 99, target);
        QVERIFY(emptySource.replicasToClose.isEmpty());
        QVERIFY(emptySource.replicasToCreate.isEmpty());
        const auto sameSource = planReplicaSync(entries, target.hwnd, target);
        QVERIFY(sameSource.replicasToClose.isEmpty());
        QVERIFY(sameSource.replicasToCreate.isEmpty());
    }

    void preservesInsertionOrderAndDesiredConfig()
    {
        ReplicaWorkspace workspace;
        ReplicaConfig config;
        config.sourceTitle = QStringLiteral("EVE - Alpha");

        workspace.add(2);
        workspace.add(1, config);
        workspace.add(1);

        const QList<ReplicaId> expectedIds{2, 1};
        QCOMPARE(workspace.ids(), expectedIds);
        QCOMPARE(workspace.desiredConfig(1), config);
        QVERIFY(workspace.contains(2));
        QVERIFY(!workspace.contains(3));
    }

    void reordersOnlyWhenBothIdsExist()
    {
        ReplicaWorkspace workspace;
        workspace.add(1);
        workspace.add(2);
        workspace.add(3);

        QVERIFY(workspace.reorder(1, 3, true));
        const QList<ReplicaId> movedToEnd{2, 3, 1};
        QCOMPARE(workspace.ids(), movedToEnd);
        QVERIFY(workspace.reorder(1, 2, false));
        const QList<ReplicaId> restoredOrder{1, 2, 3};
        QCOMPARE(workspace.ids(), restoredOrder);
        QVERIFY(!workspace.reorder(1, 99, false));
        QCOMPARE(workspace.ids(), restoredOrder);
    }

    void groupsByContiguousKey()
    {
        ReplicaWorkspace workspace;
        workspace.add(1);
        workspace.add(2);
        workspace.add(3);
        workspace.add(4);

        const auto groups = workspace.groups([](ReplicaId id) {
            if (id == 1 || id == 2) {
                return QStringLiteral("source:100");
            }
            if (id == 3) {
                return QStringLiteral("source:200");
            }
            return QStringLiteral("source:100");
        });

        const QList<QList<ReplicaId>> expectedGroups{
            QList<ReplicaId>{1, 2},
            QList<ReplicaId>{3},
            QList<ReplicaId>{4},
        };
        QCOMPARE(groups, expectedGroups);
    }

    void collectionIsOrderedCommitsDesiredStateAndAppendsDormantConfigs()
    {
        ReplicaWorkspace workspace;
        ReplicaConfig desiredTwo;
        desiredTwo.sourceTitle = QStringLiteral("saved:2");
        ReplicaConfig desiredOne;
        desiredOne.sourceTitle = QStringLiteral("saved:1");
        workspace.add(2, desiredTwo);
        workspace.add(1, desiredOne);
        ReplicaConfig dormant;
        dormant.sourceTitle = QStringLiteral("EVE - Dormant");
        workspace.appendDormant(dormant);

        QList<ReplicaId> collectedIds;
        const auto snapshot = workspace.collectAndCommitConfigurations(
            [&collectedIds](ReplicaId id, ReplicaConfig config) {
                collectedIds.append(id);
                config.sourceTitle = QStringLiteral("active:%1").arg(id);
                return config;
            });

        const QList<ReplicaId> expectedIds{2, 1};
        QCOMPARE(collectedIds, expectedIds);
        QCOMPARE(workspace.desiredConfig(2).sourceTitle, QStringLiteral("active:2"));
        QCOMPARE(workspace.desiredConfig(1).sourceTitle, QStringLiteral("active:1"));

        QCOMPARE(snapshot.size(), 3);
        QCOMPARE(snapshot[0].sourceTitle, QStringLiteral("active:2"));
        QCOMPARE(snapshot[1].sourceTitle, QStringLiteral("active:1"));
        QCOMPARE(snapshot[2], dormant);
    }

    void emptyCollectorReturnsEmptyResult()
    {
        ReplicaWorkspace workspace;
        ReplicaConfig dormant;
        dormant.sourceTitle = QStringLiteral("EVE - Dormant");
        workspace.appendDormant(dormant);

        const auto snapshot = workspace.collectAndCommitConfigurations({});

        QVERIFY(snapshot.isEmpty());
    }

    void removalAlsoDropsDesiredState()
    {
        ReplicaWorkspace workspace;
        workspace.add(1);
        workspace.appendDormant({});

        QVERIFY(workspace.remove(1));
        QVERIFY(!workspace.contains(1));
        ReplicaConfig emptyConfig;
        emptyConfig.id.clear();
        QCOMPARE(workspace.desiredConfig(1), emptyConfig);
        QVERIFY(!workspace.remove(1));
        workspace.clear();
        QVERIFY(workspace.ids().isEmpty());
        QVERIFY(workspace.dormantConfigs().isEmpty());
    }
};

QTEST_GUILESS_MAIN(ReplicaWorkspaceTest)
#include "replica_workspace_test.moc"
