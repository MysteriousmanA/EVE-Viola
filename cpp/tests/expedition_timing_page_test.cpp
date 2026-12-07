#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDateTimeEdit>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QtTest>

#include "ui/expedition_timing_page.h"

class ExpeditionTimingPageTest final : public QObject {
    Q_OBJECT

private slots:
    void defaultsMatchReferenceModule()
    {
        ExpeditionTimingPage page;

        auto* factionGroup = page.findChild<QButtonGroup*>(
            QStringLiteral("expeditionFactionGroup"));
        auto* typeGroup = page.findChild<QButtonGroup*>(
            QStringLiteral("expeditionTypeGroup"));
        auto* deltaDays = page.findChild<QSpinBox*>(
            QStringLiteral("expeditionDeltaDays"));
        auto* deltaHours = page.findChild<QSpinBox*>(
            QStringLiteral("expeditionDeltaHours"));
        auto* deltaMinutes = page.findChild<QSpinBox*>(
            QStringLiteral("expeditionDeltaMinutes"));

        QVERIFY(factionGroup != nullptr);
        QVERIFY(typeGroup != nullptr);
        QVERIFY(deltaDays != nullptr);
        QVERIFY(deltaHours != nullptr);
        QVERIFY(deltaMinutes != nullptr);
        QCOMPARE(factionGroup->buttons().size(), 6);
        QCOMPARE(typeGroup->buttons().size(), 12);
        QCOMPARE(factionGroup->checkedButton()->text(), QStringLiteral("兔子"));
        QCOMPARE(typeGroup->checkedButton()->text(), QStringLiteral("10-10"));
        QCOMPARE(deltaDays->value(), 0);
        QCOMPARE(deltaHours->value(), 23);
        QCOMPARE(deltaMinutes->value(), 59);
    }

    void capitalTypesDefaultToTwoDaysTwentyThreeHoursFiftyNineMinutes()
    {
        ExpeditionTimingPage page;
        auto* deltaDays = page.findChild<QSpinBox*>(
            QStringLiteral("expeditionDeltaDays"));
        auto* deltaHours = page.findChild<QSpinBox*>(
            QStringLiteral("expeditionDeltaHours"));
        auto* deltaMinutes = page.findChild<QSpinBox*>(
            QStringLiteral("expeditionDeltaMinutes"));
        auto* dreadnought = page.findChild<QRadioButton*>(
            QStringLiteral("expeditionTypeCapitalDreadnought"));
        auto* shieldMothership = page.findChild<QRadioButton*>(
            QStringLiteral("expeditionTypeShieldMothership"));
        auto* standard = page.findChild<QRadioButton*>(
            QStringLiteral("expeditionType10_10"));

        QVERIFY(deltaDays != nullptr);
        QVERIFY(deltaHours != nullptr);
        QVERIFY(deltaMinutes != nullptr);
        QVERIFY(dreadnought != nullptr);
        QVERIFY(shieldMothership != nullptr);
        QVERIFY(standard != nullptr);

        dreadnought->click();
        QCOMPARE(deltaDays->value(), 2);
        QCOMPARE(deltaHours->value(), 23);
        QCOMPARE(deltaMinutes->value(), 59);
        shieldMothership->click();
        QCOMPARE(deltaDays->value(), 2);
        QCOMPARE(deltaHours->value(), 23);
        QCOMPARE(deltaMinutes->value(), 59);
        standard->click();
        QCOMPARE(deltaDays->value(), 0);
        QCOMPARE(deltaHours->value(), 23);
        QCOMPARE(deltaMinutes->value(), 59);
    }

    void calculationFormatsAndCopiesExpiry()
    {
        ExpeditionTimingPage page;
        auto* start = page.findChild<QDateTimeEdit*>(
            QStringLiteral("expeditionStartTime"));
        auto* deltaHours = page.findChild<QSpinBox*>(
            QStringLiteral("expeditionDeltaHours"));
        auto* deltaMinutes = page.findChild<QSpinBox*>(
            QStringLiteral("expeditionDeltaMinutes"));
        auto* calculate = page.findChild<QPushButton*>(
            QStringLiteral("calculateExpeditionExpiry"));

        QVERIFY(start != nullptr);
        QVERIFY(deltaHours != nullptr);
        QVERIFY(deltaMinutes != nullptr);
        QVERIFY(calculate != nullptr);
        QVERIFY(page.findChildren<QPushButton*>(QStringLiteral("copyExpeditionResult")).isEmpty());

        start->setDateTime(QDateTime(QDate(2026, 12, 31), QTime(23, 30)));
        page.findChild<QSpinBox*>(QStringLiteral("expeditionDeltaDays"))->setValue(0);
        deltaHours->setValue(1);
        deltaMinutes->setValue(45);
        calculate->click();

        auto* copy = page.findChild<QPushButton*>(QStringLiteral("copyExpeditionResult"));
        auto* result = page.findChild<QLabel*>(QStringLiteral("expeditionResultValue"));
        QVERIFY(copy != nullptr);
        QVERIFY(result != nullptr);
        const QString expected = QStringLiteral("兔子10-10 1月1日1时15分过期");
        QCOMPARE(result->text(), expected);
        QVERIFY(copy->isEnabled());

        copy->click();
        QCOMPARE(QApplication::clipboard()->text(), expected);
    }

    void deletingOneDuplicatePreservesOtherRowsAndRestoresEmptyHintWhenCleared()
    {
        ExpeditionTimingPage page;
        auto* calculate = page.findChild<QPushButton*>(QStringLiteral("calculateExpeditionExpiry"));
        auto* historyWidget = page.findChild<QWidget*>(QStringLiteral("expeditionHistory"));
        QVERIFY(calculate != nullptr);
        QVERIFY(historyWidget != nullptr);
        auto* history = historyWidget->layout();
        const auto deleteButton = [](QWidget* row) {
            return row->findChild<QPushButton*>(QStringLiteral("deleteExpeditionResult"));
        };

        // All three results have identical text. Only the middle card should disappear.
        calculate->click();
        calculate->click();
        calculate->click();
        QCOMPARE(history->count(), 3);
        auto* newest = history->itemAt(0)->widget();
        auto* oldest = history->itemAt(2)->widget();
        auto* removeMiddle = deleteButton(history->itemAt(1)->widget());
        QVERIFY(removeMiddle != nullptr);
        removeMiddle->click();
        QCOMPARE(history->count(), 2);
        QCOMPARE(history->itemAt(0)->widget(), newest);
        QCOMPARE(history->itemAt(1)->widget(), oldest);

        QVERIFY(deleteButton(newest) != nullptr);
        QVERIFY(deleteButton(oldest) != nullptr);
        deleteButton(newest)->click();
        deleteButton(oldest)->click();
        QCOMPARE(history->count(), 1);
        auto* hint = qobject_cast<QLabel*>(history->itemAt(0)->widget());
        QVERIFY(hint != nullptr);
        QCOMPARE(hint->text(), QStringLiteral("设置远征信息后计算"));
        QVERIFY(!hint->isHidden());

        calculate->click();
        QCOMPARE(history->count(), 1);
        QVERIFY(deleteButton(history->itemAt(0)->widget()) != nullptr);
    }

    void historyKeepsTenNewestResultsWithIndependentCopyButtons()
    {
        ExpeditionTimingPage page;
        auto* start = page.findChild<QDateTimeEdit*>(QStringLiteral("expeditionStartTime"));
        auto* calculate = page.findChild<QPushButton*>(QStringLiteral("calculateExpeditionExpiry"));
        auto* historyWidget = page.findChild<QWidget*>(QStringLiteral("expeditionHistory"));
        QVERIFY(start != nullptr);
        QVERIFY(calculate != nullptr);
        QVERIFY(historyWidget != nullptr);
        for (int day = 1; day <= 12; ++day) {
            start->setDateTime(QDateTime(QDate(2026, 11, day), QTime(0, 0)));
            calculate->click();
            QCOMPARE(page.findChildren<QPushButton*>(QStringLiteral("copyExpeditionResult")).size(),
                qMin(day, 10));
        }

        auto* history = historyWidget->layout();
        QCOMPARE(history->count(), 10);
        // Inspect display order and copy each retained result after all calculations.
        for (int index = 0; index < 10; ++index) {
            auto* row = history->itemAt(index)->widget();
            auto* result = row->findChild<QLabel*>(QStringLiteral("expeditionResultValue"));
            auto* copy = row->findChild<QPushButton*>(QStringLiteral("copyExpeditionResult"));
            QVERIFY(result != nullptr);
            QVERIFY(copy != nullptr);
            const QString expected = QStringLiteral("兔子10-10 11月%1日23时59分过期").arg(12 - index);
            QCOMPARE(result->text(), expected);
            copy->click();
            QCOMPARE(QApplication::clipboard()->text(), expected);
        }
    }
};

QTEST_MAIN(ExpeditionTimingPageTest)

#include "expedition_timing_page_test.moc"
