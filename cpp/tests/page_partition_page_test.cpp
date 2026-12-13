#include <QtTest>

#include <QCheckBox>
#include <QPushButton>
#include <QScreen>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTableWidget>

#include "platform/frontmost_window_monitor.h"
#include "ui/page_partition_page.h"

namespace {

PagePartitionConfig filteredConfig()
{
    PagePartitionConfig config;
    config.onlyShowWhenEveDetected = true;
    config.lines = {{QStringLiteral("line"), QPoint(10, 20), QPoint(100, 20)}};
    return config;
}

bool hasOverlay(QScreen* screen)
{
    for (auto* widget : QApplication::topLevelWidgets()) {
        if (widget->objectName() == QStringLiteral("pagePartitionOverlay")
            && widget->isVisible() && widget->geometry() == screen->geometry()) {
            return true;
        }
    }
    return false;
}

} // namespace

class PagePartitionPageTest final : public QObject {
    Q_OBJECT

private slots:
    void filtersByScreenWithoutChangingSavedVisibility()
    {
        PagePartitionPage page(filteredConfig());
        auto* check = page.findChild<QCheckBox*>(QStringLiteral("pagePartitionOnlyShowWhenEveDetected"));
        QVERIFY(check && check->isChecked());
        auto* screen = QGuiApplication::primaryScreen();
        QSignalSpy changed(&page, &PagePartitionPage::configurationChanged);
        QVERIFY(!hasOverlay(screen));
        page.setFrontmostEveScreens({screen->name()});
        QVERIFY(hasOverlay(screen));
        page.setCaptureOverlaySuppressed(true);
        QVERIFY(!hasOverlay(screen));
        page.setCaptureOverlaySuppressed(false);
        QVERIFY(hasOverlay(screen));
        page.setFishModeSuppressed(true);
        QVERIFY(!hasOverlay(screen));
        page.setFishModeSuppressed(false);
        QVERIFY(hasOverlay(screen));
        page.setFrontmostEveScreens({QStringLiteral("another display")});
        QVERIFY(!hasOverlay(screen));
        QVERIFY(page.partitionConfig().visible);
        QCOMPARE(changed.count(), 0);
        check->click();
        QVERIFY(hasOverlay(screen));
        QVERIFY(!page.partitionConfig().needsEveMonitoring());
        check->click();
        QVERIFY(!hasOverlay(screen));
        QVERIFY(page.partitionConfig().needsEveMonitoring());
        page.setFrontmostEveScreens({screen->name()});
        auto config = page.partitionConfig();
        config.visible = false;
        page.setPartitionConfig(config);
        QVERIFY(!hasOverlay(screen));
        QVERIFY(!config.needsEveMonitoring());
        config.visible = true;
        config.lines.clear();
        QVERIFY(!config.needsEveMonitoring());
    }

    void frontmostWindowChangesOnDesktop()
    {
        if (QGuiApplication::platformName() != QStringLiteral("windows")) {
            QSKIP("Requires an interactive Windows desktop");
        }
        const auto screens = QGuiApplication::screens();
        auto* primary = screens.first();
        const auto centerOn = [](QWidget& window, QScreen* screen) {
            window.setScreen(screen);
            window.resize(320, 220);
            window.move(screen->availableGeometry().center() - QPoint(160, 110));
        };
        // Supply known handles in place of the catalog's process identity check.
        // Use normal application windows above the existing desktop for this test.
        const auto flags = Qt::Window | Qt::WindowStaysOnTopHint;
        QWidget game(nullptr, flags);
        QWidget otherGame(nullptr, flags);
        QWidget browser(nullptr, flags);
        centerOn(game, primary);
        game.show();
        QList<WindowInfo> clients{{game.winId(), QStringLiteral("game")}};
        if (screens.size() > 1) {
            centerOn(otherGame, screens.at(1));
            otherGame.show();
            clients.append({otherGame.winId(), QStringLiteral("other game")});
        }
        PagePartitionPage page(filteredConfig());
        FrontmostWindowMonitor monitor;
        connect(&monitor, &FrontmostWindowMonitor::frontmostEveScreensChanged,
            &page, &PagePartitionPage::setFrontmostEveScreens);
        monitor.setEveWindows(clients);
        QTRY_VERIFY(hasOverlay(primary));
        centerOn(browser, primary);
        browser.showMaximized();
        QTRY_VERIFY(!hasOverlay(primary));
        if (screens.size() > 1) {
            QVERIFY(hasOverlay(screens.at(1)));
        }
        browser.showMinimized();
        QTRY_VERIFY(hasOverlay(primary));
        browser.showNormal();
        browser.raise();
        QTRY_VERIFY(!hasOverlay(primary));
        game.raise();
        game.activateWindow();
        QTRY_VERIFY(hasOverlay(primary));
        browser.raise();
        browser.activateWindow();
        QTRY_VERIFY(!hasOverlay(primary));
        if (screens.size() > 1) {
            centerOn(browser, screens.at(1));
            QTRY_VERIFY(hasOverlay(primary));
            QTRY_VERIFY(!hasOverlay(screens.at(1)));
        }
        browser.hide();
        QTRY_VERIFY(hasOverlay(primary));
        game.showMinimized();
        QTRY_VERIFY(!hasOverlay(primary));
        game.showNormal();
        QTRY_VERIFY(hasOverlay(primary));
        monitor.setEveWindows({});
        QVERIFY(!hasOverlay(primary));
    }

    void rendersPersistedLinesAndStableControls()
    {
        PagePartitionConfig config;
        config.visible = false;
        config.defaultWidth = 4;
        config.defaultColor = QColor(QStringLiteral("#123456"));
        config.selectedColor = QColor(QStringLiteral("#ff00aa"));
        config.lines = {
            {QStringLiteral("horizontal-id"), QPoint(-300, 40), QPoint(500, 40),
             QColor(QStringLiteral("#0088ff")), 2, QStringLiteral("上边界")},
            {QStringLiteral("vertical-id"), QPoint(120, -50), QPoint(120, 600),
             QColor(QStringLiteral("#00cc88")), 3, QStringLiteral("侧边界")},
        };

        PagePartitionPage page(config);
        auto* table = page.findChild<QTableWidget*>(QStringLiteral("pagePartitionTable"));
        auto* width = page.findChild<QSpinBox*>(QStringLiteral("pagePartitionDefaultWidth"));
        auto* redraw = page.findChild<QPushButton*>(QStringLiteral("redrawPagePartitionLine"));
        auto* visibility = page.findChild<QPushButton*>(
            QStringLiteral("togglePagePartitionVisibility"));
        QVERIFY(table != nullptr);
        QVERIFY(width != nullptr);
        QVERIFY(redraw != nullptr);
        QVERIFY(visibility != nullptr);
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(table->item(1, 3)->foreground().color(), QColor(Qt::black)); // Green swatch.
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("水平"));
        QCOMPARE(table->item(1, 1)->text(), QStringLiteral("垂直"));
        QCOMPARE(width->value(), 4);
        QCOMPARE(visibility->text(), QStringLiteral("显示线条"));
        QVERIFY(!redraw->isEnabled());

        table->setCurrentCell(1, 0);
        QVERIFY(redraw->isEnabled());
    }

    void settingsChangesUpdateConfigurationAndEmit()
    {
        PagePartitionConfig config;
        config.visible = false;
        PagePartitionPage page(config);
        QSignalSpy changed(&page, &PagePartitionPage::configurationChanged);
        auto* width = page.findChild<QSpinBox*>(QStringLiteral("pagePartitionDefaultWidth"));
        auto* visibility = page.findChild<QPushButton*>(
            QStringLiteral("togglePagePartitionVisibility"));
        QVERIFY(width != nullptr);
        QVERIFY(visibility != nullptr);

        width->setValue(7);
        QCOMPARE(page.partitionConfig().defaultWidth, 7);
        QCOMPARE(changed.count(), 1);

        visibility->click();
        QVERIFY(page.partitionConfig().visible);
        QCOMPARE(changed.count(), 2);
        QCOMPARE(visibility->text(), QStringLiteral("隐藏线条"));
    }
};

QTEST_MAIN(PagePartitionPageTest)

#include "page_partition_page_test.moc"
