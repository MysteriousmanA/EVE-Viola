#include <QtTest>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QJsonObject>
#include <QTimeZone>
#include "features/page_partition/page_partition_model.h"
#include "features/expedition_timing/expedition_timing_service.h"
#include "features/replica_list/statistics_workload_estimator.h"
#include "features/replica_list/replica_layout.h"
#include "features/desktop_pet/desktop_pet_settings_store.h"

class PageFeatureServicesTest final : public QObject
{
    Q_OBJECT
  private slots:
    void layoutKeepsIndependentRegionGridsOnTheSameScreen()
    {
        const QRect screen(-1280, 40, 1280, 760);
        const ReplicaLayout input{
            {{-810, 102, 95, 52}, {-607, 99, 91, 52}, {-706, 104, 96, 51},
             {-806, 155, 90, 56}, {-710, 158, 94, 50}, {-610, 154, 90, 51}},
            {{-710, 110, 64, 45}, {-712, 162, 64, 45}, {-707, 212, 64, 45},
             {-708, 261, 64, 45}, {-711, 310, 64, 45}},
            {{-680, 148, 42, 42}}};
        const auto layout = optimizeReplicaLayout(input, screen);
        QVERIFY(layout);
        const auto& local = layout->at(0);
        QCOMPARE(local[0].top(), local[1].top());
        QCOMPARE(local[1].top(), local[2].top());
        QCOMPARE(local[3].top(), local[4].top());
        QCOMPARE(local[4].top(), local[5].top());
        QCOMPARE(local[0].left(), local[3].left());
        QCOMPARE(local[2].left(), local[4].left());
        QCOMPARE(local[1].left(), local[5].left());
        QVERIFY(local[0].left() < local[2].left() && local[2].left() < local[1].left());
        const auto& waves = layout->at(1);
        for (int i = 1; i < waves.size(); ++i) {
            QCOMPARE(waves[i].left(), waves.first().left());
            QVERIFY(waves[i].top() > waves[i - 1].bottom());
        }
        QCOMPARE(layout->last(), input.last());
        QList<QRect> occupied;
        for (int group = 0; group < input.size(); ++group) {
            for (int i = 0; i < input[group].size(); ++i) {
                const auto rect = layout->at(group)[i];
                QCOMPARE(rect.size(), input[group][i].size());
                QVERIFY(screen.contains(rect));
                for (const auto& other : occupied) { QVERIFY(!other.intersects(rect)); }
                occupied.append(rect);
            }
        }
        QVERIFY(optimizeReplicaLayout(*layout, screen) == layout);
    }
    void layoutKeepsEmptyCellsAndFitsStackedWindowsAtScreenEdges()
    {
        const ReplicaLayout sparse{{{5, 8, 60, 40}, {70, 10, 60, 40}, {72, 58, 60, 40}}};
        const auto aligned = optimizeReplicaLayout(sparse, QRect(0, 0, 200, 150));
        QVERIFY(aligned);
        QCOMPARE(aligned->first()[0].top(), aligned->first()[1].top());
        QCOMPARE(aligned->first()[1].left(), aligned->first()[2].left());

        const QRect stacked(95, 90, 50, 50);
        const ReplicaLayout pile{{stacked, stacked, stacked, stacked}};
        const auto packed = optimizeReplicaLayout(pile, QRect(0, 0, 100, 100));
        QVERIFY(packed);
        const QList<QRect> expected{{0, 0, 50, 50}, {50, 0, 50, 50},
                                    {0, 50, 50, 50}, {50, 50, 50, 50}};
        QCOMPARE(packed->first(), expected);
        QVERIFY(!optimizeReplicaLayout(pile, QRect(0, 0, 99, 100)));
    }
    void movingGroupsSnapsFlushAndKeepsTheWholeFrameInsideTheScreen()
    {
        const QRect screen(-800, 30, 800, 600);
        const QList<QRect> group{{-700, 100, 100, 60}, {-600, 100, 100, 60}};
        const QRect other(-400, 120, 120, 100);
        for (const QPoint delta : {QPoint(96, 18), QPoint(111, 20)}) {
            const auto moved = moveReplicaGroup(group, delta, screen, {other});
            QCOMPARE(replicaGroupBounds(moved), QRect(-600, 120, 200, 60));
            QCOMPARE(moved[0].right() + 1, moved[1].left());
            QCOMPARE(moved[1].right() + 1, other.left());
        }
        const auto clamped = moveReplicaGroup(group, {-900, -500}, screen, {other});
        QCOMPARE(replicaGroupBounds(clamped).topLeft(), screen.topLeft());
    }
    void scalingKeepsOppositeCornerAndStopsAtNeighborsAndMinimumSize()
    {
        const QRect screen(0, 0, 800, 600);
        const QList<QRect> group{{100, 100, 120, 80}, {220, 100, 120, 80}};
        const QList<ReplicaSizeConstraint> limits(2, ReplicaSizeConstraint{{45, 30}, 1.5});
        const auto smaller = resizeReplicaGroup(group, limits, Qt::TopEdge | Qt::LeftEdge,
                                                {600, 200}, screen, {});
        QCOMPARE(smaller[0].size(), QSize(45, 30));
        QCOMPARE(smaller[1].size(), QSize(45, 30));
        QCOMPARE(smaller[1].bottomRight(), group[1].bottomRight());
        QCOMPARE(smaller[0].right() + 1, smaller[1].left());

        const QRect other(400, 0, 100, 500);
        const auto larger = resizeReplicaGroup(group, limits, Qt::RightEdge, {500, 0}, screen, {other});
        QCOMPARE(replicaGroupBounds(larger), QRect(100, 90, 300, 100));
        QCOMPARE(larger[0].size(), QSize(150, 100));
        QCOMPARE(larger[1].right() + 1, other.left());
    }
    void scaledRowsUseRoundedSourceHeightsAndKeepSharedEdges()
    {
        const QList<QRect> group{{10, 10, 101, 57}, {10, 67, 101, 57}};
        const QList<ReplicaSizeConstraint> limits(2, ReplicaSizeConstraint{{54, 30}, 16.0 / 9});
        const auto scaled = resizeReplicaGroup(group, limits, Qt::BottomEdge | Qt::RightEdge,
                                               {101, 114}, QRect(0, 0, 500, 500), {});
        QCOMPARE(scaled[0], QRect(10, 10, 202, 114));
        QCOMPARE(scaled[1], QRect(10, 124, 202, 114));
        const auto limited = resizeReplicaGroup(group, limits, Qt::BottomEdge | Qt::RightEdge,
                                                {1000, 1000}, QRect(0, 0, 500, 210), {});
        QCOMPARE(limited[0].bottom() + 1, limited[1].top());
        QCOMPARE(limited[1].bottom(), 209);
        QCOMPARE(limited[1].height(), qRound(limited[1].width() * 9.0 / 16));
    }
    void crowdedScreenOffersASmallerPreviewWithinMinimumSizes()
    {
        const ReplicaLayout input{{{0, 0, 200, 100}, {200, 0, 200, 100}}};
        const QList<ReplicaSizeConstraint> limits(2, ReplicaSizeConstraint{{60, 30}, 2.0});
        const auto fit = optimizeReplicaLayout(input, QRect(0, 0, 300, 220), {limits});
        QVERIFY(fit);
        QCOMPARE(fit->first()[0].size(), QSize(150, 75));
        QCOMPARE(fit->first()[0].right() + 1, fit->first()[1].left());
        QVERIFY(!optimizeReplicaLayout(input, QRect(0, 0, 119, 59), {limits}));
    }
    void identicalPetSettingsDoNotRewriteFile()
    {
        QTemporaryDir directory;
        DesktopPetSettingsStore store(directory.path());
        const QJsonObject settings{{QStringLiteral("enabled"), true}};
        QVERIFY(store.save(settings));
        QFile file(directory.filePath(QStringLiteral("desktopPet.json")));
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(QDateTime(QDate(2000, 1, 1), QTime(0, 0)),
                                 QFileDevice::FileModificationTime));
        const auto before = QFileInfo(file).lastModified();
        file.close();
        QVERIFY(store.save(settings));
        QCOMPARE(QFileInfo(file).lastModified(), before);
    }
    void undoLinesPreservesSettings()
    {
        PagePartitionModel model;
        PagePartitionLine first;
        first.id = QStringLiteral("first");
        PagePartitionLine second;
        second.id = QStringLiteral("second");
        model.addLine(first);
        model.addLine(second);
        model.moveLine(1, 0);
        model.setDefaultWidth(7);
        QVERIFY(model.undo());
        QCOMPARE(model.config().lines.front().id, first.id);
        QCOMPARE(model.config().defaultWidth, 7);
        model.removeLine(0);
        QVERIFY(model.undo());
        QCOMPARE(model.config().lines.size(), 2);
        model.clearLines();
        QVERIFY(model.config().lines.isEmpty());
        QVERIFY(model.undo());
        QCOMPARE(model.config().lines.size(), 2);
    }
    void invalidMovesDoNotCreateUndoHistory()
    {
        PagePartitionModel model;
        model.moveLine(-1, 0);
        model.removeLine(0);
        model.updateLine(0, {});
        QVERIFY(!model.canUndo());
        QVERIFY(!model.undo());
    }
    void undoHistoryIsBounded()
    {
        PagePartitionModel model;
        for (int i = 0; i < 25; ++i) {
            PagePartitionLine line;
            line.id = QString::number(i);
            model.addLine(line);
        }
        for (int i = 0; i < 20; ++i) {
            QVERIFY(model.undo());
        }
        QVERIFY(!model.undo());
        QCOMPARE(model.config().lines.size(), 5);
    }
    void expiryCrossesYearAndSupportsNegativeOffsets()
    {
        const QDateTime start(QDate(2026, 12, 31), QTime(23, 50), QTimeZone::UTC);
        QCOMPARE(ExpeditionTimingService::expiryText(start, {0, 0, 20}, {}, {}),
                 QStringLiteral("兔子1-10 1月1日0时10分过期"));
        QCOMPARE(ExpeditionTimingService::expiryText(start, {-1, 0, -10}, QStringLiteral("天蛇"),
                                                     QStringLiteral("三无畏")),
                 QStringLiteral("天蛇三无畏 12月30日23时40分过期"));
        QCOMPARE(ExpeditionTimingService::defaultDuration(QStringLiteral("三无畏")).days, 2);
        QCOMPARE(ExpeditionTimingService::defaultDuration(QStringLiteral("1-10")).days, 0);
    }
    void sameSourceCapturesAndRegionsAreMerged()
    {
        const QRect region(0, 0, 10, 10);
        const auto merged = estimateStatisticsWorkload({{1, QSize(100, 100), region, 100},
                                                        {1, QSize(100, 100), region, 200},
                                                        {1, QSize(100, 100), region, 100}});
        QCOMPARE(merged.capturePixelsPerSecond, 100000.0);
        QCOMPARE(merged.scanPixelsPerSecond, 1000.0);
        const auto distinct = estimateStatisticsWorkload(
            {{1, QSize(100, 100), region, 100}, {1, QSize(100, 100), QRect(20, 20, 10, 10), 100}});
        QCOMPARE(distinct.capturePixelsPerSecond, 100000.0);
        QCOMPARE(distinct.scanPixelsPerSecond, 2000.0);
        const auto unknown = estimateStatisticsWorkload({{1, {}, std::nullopt, 100}});
        QCOMPARE(unknown.capturePixelsPerSecond, -1.0);
        QCOMPARE(unknown.scanPixelsPerSecond, -1.0);
    }
    void corruptPetSettingsAreNeverOverwritten()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("desktopPet.json"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray corrupt("{broken");
        QCOMPARE(file.write(corrupt), corrupt.size());
        file.close();
        DesktopPetSettingsStore store(directory.path());
        const auto loaded = store.load();
        QVERIFY(loaded.parseFailed);
        QVERIFY(!loaded.writable);
        QVERIFY(!store.save({{QStringLiteral("enabled"), true}}));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), corrupt);
    }
    void petSettingsAndAvatarRoundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetSettingsStore store(directory.path());
        const QJsonObject settings{{QStringLiteral("enabled"), true},
                                   {QStringLiteral("triggerMessages"),
                                    QJsonObject{{QStringLiteral("3"), QStringLiteral("提醒")}}}};
        QVERIFY(store.save(settings));
        QCOMPARE(store.load().settings, settings);
        QImage image(10, 12, QImage::Format_ARGB32);
        image.fill(Qt::red);
        QVERIFY(store.saveSourceImage(image));
        const auto restored = store.loadSourceImage();
        QCOMPARE(restored.size(), image.size());
        QCOMPARE(restored.pixelColor(0, 0), QColor(Qt::red));
    }
};
QTEST_GUILESS_MAIN(PageFeatureServicesTest)
#include "page_feature_services_test.moc"
