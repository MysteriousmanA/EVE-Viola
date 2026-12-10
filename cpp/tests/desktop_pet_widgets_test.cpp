#include <QtTest>

#include <QApplication>
#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <memory>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QTextBrowser>
#include <QTime>
#include <QWheelEvent>

#include "features/desktop_pet/desktop_pet_settings_store.h"
#include "features/desktop_pet/astrbot_notifier.h"
#include "ui/desktop_pet/avatar_crop_widget.h"
#include "ui/desktop_pet/floating_pet_window.h"
#include "ui/desktop_pet_page.h"

namespace {

class AstrBotTestServer {
public:
    QTcpServer server;
    QList<QByteArray> requests;
    QByteArray responseBody{"{\"status\":\"ok\"}"};
    int responseStatus{200};
    int firstResponseStatus{};
    bool holdResponse{false};

    AstrBotTestServer()
    {
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            while (server.hasPendingConnections()) {
                QTcpSocket* socket = server.nextPendingConnection();
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                QObject::connect(socket, &QTcpSocket::readyRead, socket,
                    [this, socket, buffer = QByteArray{}, handled = false]() mutable {
                        buffer += socket->readAll();
                        const auto headerEnd = buffer.indexOf("\r\n\r\n");
                        if (handled || headerEnd < 0) {
                            return;
                        }
                        int length = 0;
                        for (const QByteArray& line : buffer.left(headerEnd).split('\n')) {
                            if (line.toLower().startsWith("content-length:")) {
                                length = line.mid(15).trimmed().toInt();
                            }
                        }
                        if (buffer.size() < headerEnd + 4 + length) {
                            return;
                        }
                        handled = true;
                        requests.append(buffer);
                        if (holdResponse) {
                            return;
                        }
                        const int status = requests.size() == 1 && firstResponseStatus != 0
                            ? firstResponseStatus : responseStatus;
                        socket->write("HTTP/1.1 " + QByteArray::number(status)
                            + " Result\r\nContent-Type: application/json\r\nConnection: close\r\n"
                              "Location: http://127.0.0.1:1/redirect\r\nContent-Length: "
                            + QByteArray::number(responseBody.size()) + "\r\n\r\n" + responseBody);
                        socket->disconnectFromHost();
                    });
            }
        });
    }

    AstrBotSettings settings() const
    {
        AstrBotSettings settings;
        settings.serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        settings.apiKey = QStringLiteral("abk_test_secret");
        settings.umo = QStringLiteral("test:FriendMessage:12345");
        return settings;
    }
};

FloatingPetWindow* findPetWindow()
{
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (auto* pet = qobject_cast<FloatingPetWindow*>(widget)) {
            return pet;
        }
    }
    return nullptr;
}

void sendWheel(FloatingPetWindow& pet, int delta)
{
    const QPoint position(pet.width() / 2, 64);
    QWheelEvent event(QPointF(position), QPointF(pet.mapToGlobal(position)),
                     QPoint{}, QPoint(0, delta), Qt::NoButton, Qt::NoModifier,
                     Qt::NoScrollPhase, false);
    QApplication::sendEvent(&pet, &event);
}

} // namespace

class DesktopPetWidgetsTest final : public QObject {
    Q_OBJECT

private slots:
    void accountLogicMenuSupportsIndependentChecksAndEmptyState()
    {
        FloatingPetWindow pet;
        std::unique_ptr<QMenu> empty(pet.buildContextMenu());
        auto* submenu = empty->findChild<QMenu*>(QStringLiteral("desktopPetAccountLogicMenu"));
        QVERIFY(submenu);
        QCOMPARE(submenu->title(), QStringLiteral("逻辑分治"));
        QVERIFY(!submenu->actions().first()->isEnabled());
        pet.setLogicAccounts({{"EVE - A", "A", true}, {"EVE - B", "B", false}});
        QSignalSpy changed(&pet, &FloatingPetWindow::accountLogicEnabledChanged);
        std::unique_ptr<QMenu> menu(pet.buildContextMenu());
        submenu = menu->findChild<QMenu*>(QStringLiteral("desktopPetAccountLogicMenu"));
        QCOMPARE(submenu->actions().size(), 2);
        auto* first = submenu->actions()[0];
        auto* second = submenu->actions()[1];
        QVERIFY(first->isChecked()); QVERIFY(!second->isChecked());
        first->trigger(); second->trigger();
        QCOMPARE(changed.size(), 2);
        QCOMPARE(changed[0][0].toString(), QStringLiteral("EVE - A"));
        QCOMPARE(changed[0][1].toBool(), false);
        QCOMPARE(changed[1][0].toString(), QStringLiteral("EVE - B"));
        QCOMPARE(changed[1][1].toBool(), true);
        std::unique_ptr<QMenu> reopened(pet.buildContextMenu());
        submenu = reopened->findChild<QMenu*>(QStringLiteral("desktopPetAccountLogicMenu"));
        QVERIFY(!submenu->actions()[0]->isChecked());
        QVERIFY(submenu->actions()[1]->isChecked());
    }

    void petGeometryChangesAreCoalescedAndSavedOnDestruction()
    {
        QTemporaryDir directory;
        DesktopPetSettingsStore store(directory.path());
        auto page = std::make_unique<DesktopPetPage>(directory.path());
        auto* pet = findPetWindow();
        QVERIFY(pet);
        // Establish the initial snapshot and a recognizable modification time.
        page->setMode(DesktopPetMode::DoNotDisturb);
        QFile file(directory.filePath(QStringLiteral("desktopPet.json")));
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(QDateTime(QDate(2000, 1, 1), QTime(0, 0)),
                                 QFileDevice::FileModificationTime));
        const auto before = QFileInfo(file).lastModified();
        file.close();
        for (int i = 0; i < 20; ++i) {
            pet->move(100 + i, 200 + i);
            emit pet->positionChanged(pet->pos());
        }
        QCOMPARE(QFileInfo(file).lastModified(), before);
        QTRY_COMPARE(store.load().settings.value(QStringLiteral("x")).toInt(), pet->x());
        QCOMPARE(store.load().settings.value(QStringLiteral("y")).toInt(), pet->y());

        pet->move(321, 432);
        emit pet->positionChanged(pet->pos());
        const auto finalPosition = pet->pos();
        page.reset();
        QCOMPARE(store.load().settings.value(QStringLiteral("x")).toInt(), finalPosition.x());
        QCOMPARE(store.load().settings.value(QStringLiteral("y")).toInt(), finalPosition.y());
    }

    void contextMenuModesAreExclusiveAndStopIsSeparateFromDisable()
    {
        FloatingPetWindow pet;
        std::unique_ptr<QMenu> menu(pet.buildContextMenu());
        const auto* group = menu->findChild<QActionGroup*>();
        QVERIFY(group && group->isExclusive());
        const auto actions = group->actions();
        const QList<DesktopPetMode> defaults{
            DesktopPetMode::Resident, DesktopPetMode::Fish, DesktopPetMode::DoNotDisturb};
        QCOMPARE(actions.size(), defaults.size());
        for (int i = 0; i < defaults.size(); ++i) {
            QVERIFY(menu->actions().contains(actions[i]));
            QCOMPARE(actions[i]->objectName(), QStringLiteral("desktopPetMode_") + defaults[i].id);
            QVERIFY(!actions[i]->icon().isNull());
        }
        QVERIFY(actions.first()->isChecked());
        QSignalSpy modes(&pet, &FloatingPetWindow::modeChanged);
        QSignalSpy stopped(&pet, &FloatingPetWindow::stopSoftwareRequested);
        QSignalSpy hidden(&pet, &FloatingPetWindow::hiddenByUser);
        for (int i : {1, 1, 2, 0}) {
            actions[i]->trigger();
            int checked = 0;
            for (auto* action : actions) { checked += action->isChecked(); }
            QCOMPARE(checked, 1);
            QVERIFY(actions[i]->isChecked());
            QCOMPARE(pet.mode().id, defaults[i].id);
        }
        QCOMPARE(modes.count(), 3);
        menu->findChild<QAction*>(QStringLiteral("desktopPetStopSoftware"))->trigger();
        QCOMPARE(stopped.count(), 1);
        QCOMPARE(hidden.count(), 0);
        menu->findChild<QAction*>(QStringLiteral("desktopPetDisable"))->trigger();
        QCOMPARE(hidden.count(), 1);
        QCOMPARE(stopped.count(), 1);
    }

    void frameTracksColorEditsWithoutMovingOrFillingTransparentAvatar()
    {
        FloatingPetWindow pet;
        QImage avatar(128, 128, QImage::Format_ARGB32_Premultiplied);
        avatar.fill(Qt::transparent);
        pet.setAvatar(avatar, 128);
        pet.show();
        const auto geometry = pet.geometry();
        const auto mask = pet.mask();
        auto mode = DesktopPetMode::Resident;
        for (const auto& color : {QColor(12, 80, 195), QColor(255, 180, 50)}) {
            mode.color = color;
            pet.setMode(mode);
            const auto image = pet.grab().toImage();
            const auto dpr = image.devicePixelRatio();
            QCOMPARE(image.pixelColor(image.width() / 2, qRound(3 * dpr)), color);
            QCOMPARE(image.pixelColor(image.width() / 2, qRound(64 * dpr)).alpha(), 0);
            QCOMPARE(pet.geometry(), geometry);
            QCOMPARE(pet.mask(), mask);
        }
    }

    void doNotDisturbClearsExistingBubbleAndPreservesEnabledPet()
    {
        FloatingPetWindow pet;
        pet.show();
        pet.showMessage(QStringLiteral("提醒"));
        auto* bubble = pet.findChild<QLabel*>(QStringLiteral("desktopPetSpeechBubble"));
        QVERIFY(bubble->isVisible());
        pet.setMode(DesktopPetMode::DoNotDisturb);
        QVERIFY(pet.isVisible());
        QVERIFY(!bubble->isVisible());
        pet.showMessage(QStringLiteral("勿扰期间禁止显示"));
        QVERIFY(!bubble->isVisible());
        pet.setMode(DesktopPetMode::Resident);
        pet.showMessage(QStringLiteral("恢复提醒"));
        QVERIFY(bubble->isVisible());
    }

    void defaultModesHaveDistinctColorsAndPolicies()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetPage page(directory.path());
        const auto resident = page.mode();
        QCOMPARE(resident.id, QStringLiteral("resident"));
        QVERIFY(resident.showReplicas && resident.triggerLogic && resident.allowJump);
        QVERIFY(!resident.notifyAstrBot && resident.monitorsRules());
        page.setMode(DesktopPetMode::Fish);
        const auto fish = page.mode();
        QVERIFY(!fish.showReplicas && !fish.triggerLogic && !fish.allowJump);
        QVERIFY(!fish.notifyAstrBot && fish.monitorsRules());
        page.setMode(DesktopPetMode::DoNotDisturb);
        const auto quiet = page.mode();
        QVERIFY(!quiet.showReplicas && !quiet.triggerLogic && !quiet.allowJump);
        QVERIFY(!quiet.notifyAstrBot && !quiet.monitorsRules());
        QVERIFY(resident.color.isValid() && fish.color.isValid() && quiet.color.isValid());
        QVERIFY(resident.color != fish.color && resident.color != quiet.color && fish.color != quiet.color);
    }

    void legacyPushPreferencesMigrate_data()
    {
        QTest::addColumn<QJsonObject>("legacy");
        QTest::addColumn<bool>("resident");
        QTest::addColumn<bool>("fish");
        QTest::newRow("shared") << QJsonObject{{"enabled", true}} << true << true;
        QTest::newRow("fish-only") << QJsonObject{{"enabled", true}, {"residentEnabled", false}} << false << true;
        QTest::newRow("resident-only") << QJsonObject{{"enabled", false}, {"residentEnabled", true}} << true << false;
    }

    void legacyPushPreferencesMigrate()
    {
        QFETCH(QJsonObject, legacy);
        QFETCH(bool, resident);
        QFETCH(bool, fish);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetSettingsStore store(directory.path());
        QVERIFY(store.save({{"mode", "fish"}, {"astrBot", legacy}}));
        {
            DesktopPetPage page(directory.path());
            QCOMPARE(page.mode().id, DesktopPetMode::Fish.id);
            QCOMPARE(page.mode().notifyAstrBot, fish);
            page.setMode(DesktopPetMode::DoNotDisturb);
            QVERIFY(!page.mode().notifyAstrBot);
            page.setMode(DesktopPetMode::Resident);
            QCOMPARE(page.mode().notifyAstrBot, resident);
        }
        const auto saved = store.load().settings;
        QCOMPARE(saved.value("modes").toArray().size(), 3);
        const auto connection = saved.value("astrBot").toObject();
        QVERIFY(!connection.contains("enabled") && !connection.contains("residentEnabled"));
        DesktopPetPage restored(directory.path());
        QCOMPARE(restored.mode().id, DesktopPetMode::Resident.id);
        QCOMPARE(restored.mode().notifyAstrBot, resident);
        restored.setMode(DesktopPetMode::Fish);
        QCOMPARE(restored.mode().notifyAstrBot, fish);
    }

    void savedColorAndMonitoringPolicyReachPetAndMenu()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetSettingsStore store(directory.path());
        const QJsonObject mode{{"id", "custom"}, {"name", "Quiet"}, {"color", "#1e8083"},
                               {"monitorLogic", false}, {"notifyAstrBot", true}};
        QVERIFY(store.save({{"mode", "custom"}, {"modes", QJsonArray{mode}}}));
        DesktopPetPage page(directory.path());
        const QColor expected(0x1e, 0x80, 0x83);
        QCOMPARE(page.mode().color, expected);
        QVERIFY(!page.mode().monitorsRules() && !page.mode().notifyAstrBot);
        auto* color = page.findChild<QPushButton*>(QStringLiteral("desktopPetModeColor"));
        QVERIFY(color && !color->icon().isNull());
        QVERIFY(color->text().contains(expected.name(), Qt::CaseInsensitive));
        auto* remove = page.findChild<QPushButton*>(QStringLiteral("desktopPetDeleteMode"));
        QVERIFY(remove && !remove->isEnabled());
        auto* pet = findPetWindow();
        QVERIFY(pet);
        QCOMPARE(pet->mode(), page.mode());
        std::unique_ptr<QMenu> menu(pet->buildContextMenu());
        auto* action = menu->findChild<QAction*>(QStringLiteral("desktopPetMode_custom"));
        QVERIFY(action && action->isChecked());
        const auto swatch = action->icon().pixmap(16, 16).toImage();
        QCOMPARE(swatch.pixelColor(swatch.rect().center()), expected);
    }

    void monitoringControlsActionsAndNotificationsIndependently()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetPage page(directory.path());
        auto* monitor = page.findChild<QCheckBox*>(QStringLiteral("desktopPetMonitorLogic"));
        auto* logic = page.findChild<QCheckBox*>(QStringLiteral("desktopPetTriggerLogic"));
        auto* jump = page.findChild<QCheckBox*>(QStringLiteral("desktopPetAllowJump"));
        auto* notify = page.findChild<QCheckBox*>(QStringLiteral("desktopPetNotifyAstrBot"));
        auto* test = page.findChild<QPushButton*>(QStringLiteral("desktopPetAstrBotTest"));
        QVERIFY(monitor && logic && jump && notify && test);
        notify->click();
        QSignalSpy changes(&page, &DesktopPetPage::modeChanged);
        logic->click();
        QVERIFY(!changes.isEmpty());
        QCOMPARE(changes.last().first().value<DesktopPetMode>(), page.mode());
        QVERIFY(page.mode().monitorsRules() && !page.mode().executesRules() && page.mode().notifyAstrBot);
        QVERIFY(!jump->isEnabled() && !page.mode().allowsAutomaticActivation());
        QVERIFY(notify->isEnabled() && test->isEnabled());

        monitor->click();
        QVERIFY(!page.mode().monitorsRules() && !page.mode().notifyAstrBot);
        QVERIFY(!logic->isEnabled());
        QVERIFY(!notify->isChecked() && !notify->isEnabled() && !test->isEnabled());
        monitor->click();
        QVERIFY(logic->isEnabled() && notify->isEnabled() && !notify->isChecked() && test->isEnabled());
        logic->setChecked(true);
        QVERIFY(jump->isEnabled());
    }

    void customModeEditsSyncWithPetMenuAndSurviveRestart()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetSettingsStore store(directory.path());
        DesktopPetMode custom;
        {
            DesktopPetPage page(directory.path());
            auto* pet = findPetWindow();
            auto* combo = page.findChild<QComboBox*>(QStringLiteral("desktopPetMode"));
            auto* add = page.findChild<QPushButton*>(QStringLiteral("desktopPetAddMode"));
            auto* name = page.findChild<QLineEdit*>(QStringLiteral("desktopPetModeName"));
            auto* replicas = page.findChild<QCheckBox*>(QStringLiteral("desktopPetShowReplicas"));
            auto* monitor = page.findChild<QCheckBox*>(QStringLiteral("desktopPetMonitorLogic"));
            auto* logic = page.findChild<QCheckBox*>(QStringLiteral("desktopPetTriggerLogic"));
            auto* jump = page.findChild<QCheckBox*>(QStringLiteral("desktopPetAllowJump"));
            auto* notify = page.findChild<QCheckBox*>(QStringLiteral("desktopPetNotifyAstrBot"));
            QVERIFY(pet && combo && add && name && replicas && monitor && logic && jump && notify);
            add->click();
            QCOMPARE(combo->count(), 4);
            const auto id = combo->currentData().toString();
            QVERIFY(!id.isEmpty());
            QVERIFY(replicas->isChecked() && monitor->isChecked() && logic->isChecked());
            QVERIFY(jump->isChecked() && !notify->isChecked());
            const auto originalName = page.mode().name;
            name->setText(DesktopPetMode::Resident.name);
            emit name->editingFinished();
            QCOMPARE(name->text(), originalName);
            name->setText(QStringLiteral("观察 & 提醒"));
            emit name->editingFinished();
            replicas->click();
            jump->click();
            notify->click();
            custom = page.mode();
            QCOMPARE(custom.id, id);
            QCOMPARE(custom.name, QStringLiteral("观察 & 提醒"));
            QVERIFY(!custom.showReplicas && custom.triggerLogic && !custom.allowJump && custom.notifyAstrBot);
            QCOMPARE(pet->mode(), custom);

            combo->setCurrentIndex(combo->findData(DesktopPetMode::Resident.id));
            QCOMPARE(pet->mode().id, DesktopPetMode::Resident.id);
            QVERIFY(replicas->isChecked() && jump->isChecked() && !notify->isChecked());
            std::unique_ptr<QMenu> menu(pet->buildContextMenu());
            auto* action = menu->findChild<QAction*>(QStringLiteral("desktopPetMode_") + id);
            QVERIFY(action && menu->actions().contains(action) && !action->isChecked());
            QCOMPARE(action->text(), QStringLiteral("观察 && 提醒"));
            QVERIFY(!action->icon().isNull());
            action->trigger();
            QCOMPARE(combo->currentData().toString(), id);
            QCOMPARE(page.mode(), custom);
            QVERIFY(!replicas->isChecked() && !jump->isChecked() && notify->isChecked());
        }
        const auto saved = store.load().settings;
        QCOMPARE(saved.value("mode").toString(), custom.id);
        DesktopPetPage restored(directory.path());
        QCOMPARE(restored.mode(), custom);
        auto* pet = findPetWindow();
        QVERIFY(pet);
        QCOMPARE(pet->mode(), custom);
        auto* remove = restored.findChild<QPushButton*>(QStringLiteral("desktopPetDeleteMode"));
        QVERIFY(remove && remove->isEnabled());
        QTimer::singleShot(0, &restored, [] {
            if (auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if (auto* yes = dialog->button(QMessageBox::Yes)) { yes->click(); }
                else { dialog->reject(); }
            }
        });
        remove->click();
        QVERIFY(restored.mode().id != custom.id);
        QCOMPARE(pet->mode(), restored.mode());
        std::unique_ptr<QMenu> menu(pet->buildContextMenu());
        QVERIFY(!menu->findChild<QAction*>(QStringLiteral("desktopPetMode_") + custom.id));
        QTRY_COMPARE(store.load().settings.value("modes").toArray().size(), 3);
    }

    void notificationChannelsRespectModeAndRestoreSavedPreferences()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        AstrBotTestServer server;
        QVERIFY(server.server.listen(QHostAddress::LocalHost, 0));
        DesktopPetSettingsStore store(directory.path());
        QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::green);
        QVERIFY(store.saveSourceImage(image));
        QVERIFY(store.save(QJsonObject{
            {QStringLiteral("astrBot"), server.settings().toJson()},
            {QStringLiteral("triggerMessages"), QJsonObject{{QStringLiteral("1"), QStringLiteral("提醒")}}}}));
        {
            DesktopPetPage page(directory.path());
            QCOMPARE(page.mode().id, DesktopPetMode::Resident.id);
            auto* test = page.findChild<QPushButton*>(QStringLiteral("desktopPetAstrBotTest"));
            QVERIFY(test->isEnabled());
            auto* enabled = page.findChild<QCheckBox*>(QStringLiteral("desktopPetNotifyAstrBot"));
            QVERIFY(enabled);
            enabled->setChecked(false);
            test->click();
            QTRY_COMPARE(server.requests.size(), 1);
            QVERIFY(server.requests.last().contains(QStringLiteral("测试消息").toUtf8()));
            enabled->setChecked(true);
            page.showRuleMessage(1, QStringLiteral("EVE - Alpha"));
            QTRY_COMPARE(server.requests.size(), 2);
            QVERIFY(server.requests.last().contains(QStringLiteral("Alpha：提醒").toUtf8()));
            auto* pet = findPetWindow();
            QVERIFY(pet->isVisible());
            page.setMode(DesktopPetMode::Fish);
            QVERIFY(test->isEnabled());
            QVERIFY(!enabled->isChecked());
            enabled->setChecked(true);
            // The same account and rule remain on cooldown across mode changes.
            page.showRuleMessage(1, QStringLiteral("EVE - Alpha"));
            page.showRuleMessage(1, QStringLiteral("EVE - Beta"));
            QTRY_COMPARE(server.requests.size(), 3);
            QVERIFY(server.requests.last().contains(QStringLiteral("Beta：提醒").toUtf8()));
            QTRY_VERIFY(page.findChild<QLabel*>(QStringLiteral("desktopPetAstrBotStatus"))
                            ->text().contains(QStringLiteral("已接受")));
            page.setMode(DesktopPetMode::DoNotDisturb);
            QVERIFY(!test->isEnabled());
            QVERIFY(!pet->isVisible());
            page.showRuleMessage(1, QStringLiteral("EVE - Silent"));
            QVERIFY(!pet->isVisible());
            page.setMode(DesktopPetMode::Resident);
            QVERIFY(test->isEnabled());
            page.showRuleMessage(1, QStringLiteral("EVE - Gamma"));
            QVERIFY(pet->isVisible());
            QTRY_COMPARE(server.requests.size(), 4);
            QVERIFY(server.requests.last().contains(QStringLiteral("Gamma：提醒").toUtf8()));
            page.setMode(DesktopPetMode::DoNotDisturb);
        }
        DesktopPetPage restored(directory.path());
        QCOMPARE(restored.mode().id, DesktopPetMode::DoNotDisturb.id);
        auto* notify = restored.findChild<QCheckBox*>(QStringLiteral("desktopPetNotifyAstrBot"));
        QVERIFY(notify && !notify->isChecked() && !notify->isEnabled());
        QVERIFY(restored.findChild<QCheckBox*>(QStringLiteral("desktopPetLocalMessagesEnabled"))->isChecked());
        restored.setMode(DesktopPetMode::Fish);
        QVERIFY(notify->isEnabled() && notify->isChecked());
    }

    void disablingMonitoringCancelsPendingAstrBotRequest()
    {
        QTemporaryDir directory;
        AstrBotTestServer server;
        QVERIFY(server.server.listen(QHostAddress::LocalHost, 0));
        server.holdResponse = true;
        DesktopPetSettingsStore store(directory.path());
        QVERIFY(store.save(QJsonObject{
            {QStringLiteral("mode"), QStringLiteral("fish")},
            {QStringLiteral("astrBot"), server.settings().toJson()},
            {QStringLiteral("triggerMessages"), QJsonObject{{QStringLiteral("1"), QStringLiteral("提醒")}}}}));
        DesktopPetPage page(directory.path());
        auto* notifier = page.findChild<AstrBotNotifier*>();
        auto* notify = page.findChild<QCheckBox*>(QStringLiteral("desktopPetNotifyAstrBot"));
        auto* monitor = page.findChild<QCheckBox*>(QStringLiteral("desktopPetMonitorLogic"));
        QVERIFY(notifier && notify && monitor);
        page.setMode(DesktopPetMode::Resident);
        notify->setChecked(true);
        page.setMode(DesktopPetMode::Fish);
        notify->setChecked(true);
        QSignalSpy results(notifier, &AstrBotNotifier::deliveryFinished);
        page.showRuleMessage(1, QStringLiteral("EVE - Alpha"));
        QTRY_COMPARE(server.requests.size(), 1);
        QCOMPARE(results.size(), 0);
        page.setMode(DesktopPetMode::Resident);
        QCOMPARE(results.size(), 0);
        page.setMode(DesktopPetMode::Fish);
        QCOMPARE(results.size(), 0);
        monitor->setChecked(false);
        QTRY_COMPARE(results.size(), 1);
        QVERIFY(!results.first().first().toBool());
    }

    void astrBotSendsAuthenticatedUtf8MessageAndDeduplicates()
    {
        AstrBotTestServer server;
        QVERIFY(server.server.listen(QHostAddress::LocalHost, 0));
        AstrBotNotifier notifier;
        QSignalSpy results(&notifier, &AstrBotNotifier::deliveryFinished);
        auto settings = server.settings();
        settings.serverUrl += QStringLiteral("/proxy/");
        const QString message = QStringLiteral("Alpha：条件已经满足");
        QVERIFY(notifier.sendMessage(settings, message, QStringLiteral("1:Alpha")));
        QVERIFY(!notifier.sendMessage(settings, message, QStringLiteral("1:Alpha")));
        QVERIFY(notifier.sendMessage(settings, message, QStringLiteral("1:Beta")));
        QTRY_COMPARE(results.count(), 2);
        QCOMPARE(server.requests.size(), 2);
        QVERIFY(results.first().first().toBool());
        const auto request = server.requests.first();
        QVERIFY(request.startsWith("POST /proxy/api/v1/im/message HTTP/1.1\r\n"));
        QVERIFY(request.contains("Authorization: Bearer abk_test_secret\r\n"));
        const auto body = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object();
        QCOMPARE(body.value(QStringLiteral("umo")).toString(), settings.umo);
        QCOMPARE(body.value(QStringLiteral("message")).toArray().first().toObject()
                     .value(QStringLiteral("text")).toString(), message);
        settings.cooldownSeconds = 0;
        QVERIFY(notifier.sendMessage(settings, message, QStringLiteral("1:Alpha")));
        // Explicit tests bypass trigger cooldown.
        QVERIFY(notifier.sendMessage(settings, message));
        QTRY_COMPARE(results.count(), 4);
    }

    void astrBotRejectsFailuresWithoutLeakingSecrets_data()
    {
        QTest::addColumn<int>("status");
        QTest::addColumn<QByteArray>("body");
        QTest::newRow("invalid-key") << 401 << QByteArray("abk_test_secret");
        QTest::newRow("missing-im-scope") << 403 << QByteArray("abk_test_secret");
        QTest::newRow("server-error") << 500 << QByteArray("{\"status\":\"ok\"}");
        QTest::newRow("application-error") << 200 << QByteArray("{\"status\":\"error\",\"message\":\"abk_test_secret\"}");
        QTest::newRow("html-login-page") << 200 << QByteArray("<html>Login</html>");
        QTest::newRow("redirect") << 302 << QByteArray("{\"status\":\"ok\"}");
    }

    void astrBotSupportsAlternateMessageRoute()
    {
        AstrBotTestServer server;
        QVERIFY(server.server.listen(QHostAddress::LocalHost, 0));
        server.firstResponseStatus = 404;
        AstrBotNotifier notifier;
        QSignalSpy results(&notifier, &AstrBotNotifier::deliveryFinished);
        QVERIFY(notifier.sendMessage(server.settings(), QStringLiteral("test")));
        QTRY_COMPARE(results.count(), 1);
        QVERIFY(results.first().first().toBool());
        QCOMPARE(server.requests.size(), 2);
        QVERIFY(server.requests.first().startsWith("POST /api/v1/im/message HTTP/1.1"));
        QVERIFY(server.requests.last().startsWith("POST /api/v1/im/messages HTTP/1.1"));
        auto settings = server.settings();
        settings.serverUrl += QStringLiteral("/api/v1/im/messages/");
        QVERIFY(notifier.sendMessage(settings, QStringLiteral("test")));
        QTRY_COMPARE(results.count(), 2);
        QCOMPARE(server.requests.size(), 3);
        QVERIFY(server.requests.last().startsWith("POST /api/v1/im/messages HTTP/1.1"));
    }

    void astrBotRejectsFailuresWithoutLeakingSecrets()
    {
        QFETCH(int, status);
        QFETCH(QByteArray, body);
        AstrBotTestServer server;
        QVERIFY(server.server.listen(QHostAddress::LocalHost, 0));
        server.responseStatus = status;
        server.responseBody = body;
        AstrBotNotifier notifier;
        QSignalSpy results(&notifier, &AstrBotNotifier::deliveryFinished);
        QVERIFY(notifier.sendMessage(server.settings(), QStringLiteral("test")));
        QTRY_COMPARE(results.count(), 1);
        QVERIFY(!results.first().first().toBool());
        QVERIFY(!results.first().at(1).toString().contains(QStringLiteral("abk_test_secret")));
        QCOMPARE(server.requests.size(), 1);
    }

    void astrBotValidatesConfigurationBeforeNetwork()
    {
        AstrBotNotifier notifier;
        QSignalSpy results(&notifier, &AstrBotNotifier::deliveryFinished);
        AstrBotSettings settings;
        QVERIFY(!notifier.sendMessage(settings, QStringLiteral("test")));
        settings.apiKey = QStringLiteral("abk_test");
        settings.umo = QStringLiteral("bot:FriendMessage:123");
        for (const auto& url : {QStringLiteral("file:///tmp/test"), QStringLiteral("http://user:secret@localhost"),
                                QStringLiteral("http://localhost?token=secret"), QStringLiteral("not a url")}) {
            settings.serverUrl = url;
            QVERIFY(!notifier.sendMessage(settings, QStringLiteral("test")));
        }
        settings.serverUrl = QStringLiteral("https://localhost/api/v1/im/message/");
        QCOMPARE(settings.messageUrl().path(), QStringLiteral("/api/v1/im/message"));
        QVERIFY(settings.validationError().isEmpty());
        settings.apiKey += QStringLiteral("\r\nInjected: header");
        QVERIFY(!notifier.sendMessage(settings, QStringLiteral("test")));
        QCOMPARE(results.count(), 6);
    }

    void astrBotBoundsPendingRequestsAndTimesOut()
    {
        AstrBotTestServer server;
        QVERIFY(server.server.listen(QHostAddress::LocalHost, 0));
        server.holdResponse = true;
        AstrBotNotifier notifier;
        QSignalSpy results(&notifier, &AstrBotNotifier::deliveryFinished);
        for (int i = 0; i < 4; ++i) {
            QVERIFY(notifier.sendMessage(server.settings(), QStringLiteral("test")));
        }
        QVERIFY(!notifier.sendMessage(server.settings(), QStringLiteral("test")));
        QCOMPARE(results.count(), 1);
        QTRY_COMPARE(server.requests.size(), 4);
        QTRY_COMPARE_WITH_TIMEOUT(results.count(), 5, 15000);
        for (const auto& result : results) {
            QVERIFY(!result.first().toBool());
        }
    }

    void astrBotPagePersistsAndPushes_data()
    {
        QTest::addColumn<bool>("localWithAvatar");
        QTest::newRow("custom-push-without-avatar") << false;
        QTest::newRow("bubble-and-push") << true;
    }

    void astrBotPagePersistsAndPushes()
    {
        QFETCH(bool, localWithAvatar);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        AstrBotTestServer server;
        QVERIFY(server.server.listen(QHostAddress::LocalHost, 0));
        DesktopPetSettingsStore store(directory.path());
        if (localWithAvatar) {
            QVERIFY(store.save(QJsonObject{}));
            QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::green);
            QVERIFY(store.saveSourceImage(image));
        }
        {
            DesktopPetPage page(directory.path());
            if (localWithAvatar) {
                page.setMode(DesktopPetMode::Fish);
            } else {
                auto* add = page.findChild<QPushButton*>(QStringLiteral("desktopPetAddMode"));
                QVERIFY(add);
                add->click();
            }
            auto* local = page.findChild<QCheckBox*>(QStringLiteral("desktopPetLocalMessagesEnabled"));
            auto* enabled = page.findChild<QCheckBox*>(QStringLiteral("desktopPetNotifyAstrBot"));
            auto* url = page.findChild<QLineEdit*>(QStringLiteral("desktopPetAstrBotServerUrl"));
            auto* key = page.findChild<QLineEdit*>(QStringLiteral("desktopPetAstrBotApiKey"));
            auto* umo = page.findChild<QLineEdit*>(QStringLiteral("desktopPetAstrBotUmo"));
            QVERIFY(local && enabled && url && key && umo);
            QVERIFY(local->isChecked());
            QVERIFY(!enabled->isChecked());
            QCOMPARE(key->echoMode(), QLineEdit::Password);
            local->setChecked(localWithAvatar);
            url->setText(server.settings().serverUrl);
            key->setText(server.settings().apiKey);
            umo->setText(server.settings().umo);
            page.findChild<QSpinBox*>(QStringLiteral("desktopPetAstrBotCooldown"))->setValue(47);
            ColorRule rule;
            rule.number = 1;
            page.setColorRules({rule});
            auto* message = page.findChild<QLineEdit*>(QStringLiteral("desktopPetRuleMessage_1"));
            QVERIFY(message);
            message->setText(QStringLiteral("条件满足"));
            page.showRuleMessage(1, QStringLiteral("EVE - Alpha"));
            QCOMPARE(server.requests.size(), 0);
            enabled->setChecked(true);
            page.showRuleMessage(1, QStringLiteral("EVE - Alpha"),
                {{QStringLiteral("EVE - Alpha"), QStringLiteral("采矿号")}});
            QTRY_COMPARE(server.requests.size(), 1);
            const auto& request = server.requests.first();
            const auto body = QJsonDocument::fromJson(
                request.mid(request.indexOf("\r\n\r\n") + 4)).object();
            QCOMPARE(body.value(QStringLiteral("message")).toArray().first().toObject()
                         .value(QStringLiteral("text")).toString(), QStringLiteral("采矿号：条件满足"));
            auto* status = page.findChild<QLabel*>(QStringLiteral("desktopPetAstrBotStatus"));
            QVERIFY(status);
            QTRY_VERIFY(status->text().contains(QStringLiteral("已接受")));
            auto* pet = findPetWindow();
            QVERIFY(pet);
            QCOMPARE(pet->isVisible(), localWithAvatar);
            if (localWithAvatar) {
                QCOMPARE(pet->findChild<QLabel*>(QStringLiteral("desktopPetSpeechBubble"))->text(),
                         QStringLiteral("采矿号：条件满足"));
            }
            message->clear();
            page.showRuleMessage(1, QStringLiteral("EVE - Beta"));
            QCOMPARE(server.requests.size(), 1);
            page.findChild<QPushButton*>(QStringLiteral("desktopPetAstrBotTest"))->click();
            QTRY_COMPARE(server.requests.size(), 2);
            QTRY_VERIFY(desktopPetModesFromSettings(store.load().settings).activeMode().notifyAstrBot);
        }
        const auto saved = store.load();
        const auto config = AstrBotSettings::fromJson(saved.settings.value(QStringLiteral("astrBot")).toObject());
        QCOMPARE(config.serverUrl, server.settings().serverUrl);
        QCOMPARE(config.apiKey, server.settings().apiKey);
        QCOMPARE(config.umo, server.settings().umo);
        QCOMPARE(config.cooldownSeconds, 47);
        QCOMPARE(saved.settings.value(QStringLiteral("localMessagesEnabled")).toBool(), localWithAvatar);
        DesktopPetPage restored(directory.path());
        auto* notify = restored.findChild<QCheckBox*>(QStringLiteral("desktopPetNotifyAstrBot"));
        QVERIFY(notify && notify->isChecked());
        restored.setMode(DesktopPetMode::Resident);
        QVERIFY(!notify->isChecked());
        QCOMPARE(restored.findChild<QCheckBox*>(QStringLiteral("desktopPetLocalMessagesEnabled"))->isChecked(), localWithAvatar);
        QCOMPARE(restored.findChild<QLineEdit*>(QStringLiteral("desktopPetAstrBotUmo"))->text(), config.umo);
    }

    void astrBotChangesPreserveCorruptSettingsFile()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QFile file(directory.filePath(QStringLiteral("desktopPet.json")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("broken json");
        file.close();
        {
            DesktopPetPage page(directory.path());
            page.findChild<QCheckBox*>(QStringLiteral("desktopPetNotifyAstrBot"))->setChecked(true);
        }
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("broken json"));
    }

    void appearanceFoldsWithoutHidingPetControlsOrResettingSliders()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetSettingsStore store(directory.path());
        QVERIFY(store.save(QJsonObject{
            {QStringLiteral("zoomPercent"), 150}, {QStringLiteral("size"), 112}}));
        DesktopPetPage page(directory.path());
        page.show();
        auto* toggle = page.findChild<QPushButton*>(QStringLiteral("desktopPetAppearanceToggle"));
        auto* enable = page.findChild<QPushButton*>(QStringLiteral("desktopPetToggle"));
        auto* status = page.findChild<QLabel*>(QStringLiteral("desktopPetStatus"));
        auto* upload = page.findChild<QPushButton*>(QStringLiteral("desktopPetUploadImage"));
        auto* crop = page.findChild<AvatarCropWidget*>();
        auto* zoom = page.findChild<QSlider*>(QStringLiteral("desktopPetZoom"));
        auto* size = page.findChild<QSlider*>(QStringLiteral("desktopPetSize"));
        auto* local = page.findChild<QCheckBox*>(QStringLiteral("desktopPetLocalMessagesEnabled"));
        QVERIFY(toggle && enable && status && upload && crop && zoom && size && local);
        QVERIFY(!toggle->isChecked());
        QVERIFY(toggle->text().contains(QStringLiteral("外观设置")));
        QVERIFY(!local->isVisibleTo(&page));
        QVERIFY(enable->isVisibleTo(&page) && status->isVisibleTo(&page));
        QVERIFY(!upload->isVisibleTo(&page) && !crop->isVisibleTo(&page));
        QVERIFY(!zoom->isVisibleTo(&page) && !size->isVisibleTo(&page));
        toggle->click();
        QVERIFY(toggle->text().contains(QStringLiteral("外观设置")));
        QVERIFY(local->isVisibleTo(&page));
        QVERIFY(upload->isVisibleTo(&page) && crop->isVisibleTo(&page));
        QVERIFY(zoom->isVisibleTo(&page) && size->isVisibleTo(&page));
        auto* zoomText = page.findChild<QLabel*>(QStringLiteral("desktopPetZoomValue"));
        auto* sizeText = page.findChild<QLabel*>(QStringLiteral("desktopPetSizeValue"));
        QVERIFY(zoomText && sizeText);
        QCOMPARE(zoomText->text(), QStringLiteral("150%"));
        QCOMPARE(sizeText->text(), QStringLiteral("112 px"));
        zoom->setValue(175);
        size->setValue(144);
        local->setChecked(false);
        toggle->click();
        QVERIFY(!local->isVisibleTo(&page));
        QVERIFY(!upload->isVisibleTo(&page) && !size->isVisibleTo(&page));
        QVERIFY(enable->isVisibleTo(&page) && status->isVisibleTo(&page));
        toggle->click();
        QVERIFY(local->isVisibleTo(&page));
        QVERIFY(!local->isChecked());
        QCOMPARE(zoom->value(), 175);
        QCOMPARE(size->value(), 144);
        QCOMPARE(zoomText->text(), QStringLiteral("175%"));
        QCOMPARE(sizeText->text(), QStringLiteral("144 px"));
    }

    void modePickerSwitchesWhileSettingsStayCollapsed()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetPage page(directory.path());
        page.show();
        auto* picker = page.findChild<QComboBox*>(QStringLiteral("desktopPetMode"));
        auto* toggle = page.findChild<QPushButton*>(QStringLiteral("desktopPetModeToggle"));
        auto* add = page.findChild<QPushButton*>(QStringLiteral("desktopPetAddMode"));
        auto* name = page.findChild<QLineEdit*>(QStringLiteral("desktopPetModeName"));
        auto* notify = page.findChild<QCheckBox*>(QStringLiteral("desktopPetNotifyAstrBot"));
        QVERIFY(picker && toggle && add && name && notify);
        QVERIFY(toggle->text().contains(QStringLiteral("运行模式")));
        QVERIFY(!toggle->isChecked() && picker->isVisibleTo(&page) && picker->isEnabled());
        QVERIFY(!add->isVisibleTo(&page) && !name->isVisibleTo(&page) && !notify->isVisibleTo(&page));

        picker->setCurrentIndex(picker->findData(DesktopPetMode::Fish.id));
        QCOMPARE(page.mode().id, DesktopPetMode::Fish.id);
        QVERIFY(!toggle->isChecked() && !name->isVisibleTo(&page));
        toggle->click();
        QVERIFY(picker->isVisibleTo(&page) && add->isVisibleTo(&page));
        QVERIFY(name->isVisibleTo(&page) && notify->isVisibleTo(&page));
        QCOMPARE(name->text(), DesktopPetMode::Fish.name);
        notify->setChecked(true);
        toggle->click();
        QVERIFY(picker->isVisibleTo(&page) && !notify->isVisibleTo(&page));
        picker->setCurrentIndex(picker->findData(DesktopPetMode::Resident.id));
        QVERIFY(!page.mode().notifyAstrBot);
        picker->setCurrentIndex(picker->findData(DesktopPetMode::Fish.id));
        QVERIFY(page.mode().notifyAstrBot && !toggle->isChecked());
    }

    void astrBotSettingsFoldIndependentlyAndKeepValues()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetPage page(directory.path());
        page.show();
        auto* toggle = page.findChild<QPushButton*>(QStringLiteral("desktopPetAstrBotToggle"));
        auto* appearance = page.findChild<QPushButton*>(QStringLiteral("desktopPetAppearanceToggle"));
        auto* mode = page.findChild<QWidget*>(QStringLiteral("desktopPetMode"));
        auto* umo = page.findChild<QLineEdit*>(QStringLiteral("desktopPetAstrBotUmo"));
        auto* test = page.findChild<QPushButton*>(QStringLiteral("desktopPetAstrBotTest"));
        auto* status = page.findChild<QLabel*>(QStringLiteral("desktopPetAstrBotStatus"));
        QVERIFY(toggle && appearance && mode && umo && test && status);
        QVERIFY(toggle->text().contains(QStringLiteral("AstrBot配置")));
        QVERIFY(!toggle->isChecked());
        QVERIFY(mode->isVisibleTo(&page));
        QVERIFY(!umo->isVisibleTo(&page));
        QVERIFY(!test->isVisibleTo(&page) && !status->isVisibleTo(&page));

        appearance->click();
        toggle->click();
        QVERIFY(appearance->isChecked());
        QVERIFY(umo->isVisibleTo(&page));
        QVERIFY(test->isVisibleTo(&page) && status->isVisibleTo(&page));
        umo->setText(QStringLiteral("test:FriendMessage:42"));
        toggle->click();
        QVERIFY(mode->isVisibleTo(&page) && appearance->isChecked());
        QVERIFY(!umo->isVisibleTo(&page) && !status->isVisibleTo(&page));
        toggle->click();
        QCOMPARE(umo->text(), QStringLiteral("test:FriendMessage:42"));
    }

    void ruleMessagesStartCollapsedAndKeepEditsWhenFolded()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetPage page(directory.path());
        page.show();
        auto* toggle = page.findChild<QPushButton*>(QStringLiteral("desktopPetRulesToggle"));
        auto* empty = page.findChild<QLabel*>(QStringLiteral("desktopPetRulesEmptyState"));
        auto* table = page.findChild<QWidget*>(QStringLiteral("desktopPetRuleMessages"));
        QVERIFY(toggle && empty && table);
        QVERIFY(toggle->text().contains(QStringLiteral("图色逻辑触发文案")));
        QVERIFY(!toggle->isChecked());
        QVERIFY(!empty->isVisibleTo(&page) && !table->isVisibleTo(&page));
        toggle->click();
        QVERIFY(empty->isVisibleTo(&page) && !table->isVisibleTo(&page));
        toggle->click();

        ColorRule rule;
        rule.number = 1;
        page.setColorRules({rule});
        QVERIFY(!toggle->isChecked() && !table->isVisibleTo(&page));
        toggle->click();
        QVERIFY(!empty->isVisibleTo(&page) && table->isVisibleTo(&page));
        auto* message = page.findChild<QLineEdit*>(QStringLiteral("desktopPetRuleMessage_1"));
        QVERIFY(message);
        message->setText(QStringLiteral("条件已满足"));
        toggle->click();
        QVERIFY(!table->isVisibleTo(&page));
        toggle->click();
        QCOMPARE(message->text(), QStringLiteral("条件已满足"));
        page.setColorRules({});
        QVERIFY(empty->isVisibleTo(&page) && !table->isVisibleTo(&page));
    }

    void cropProducesCircularAvatarAndRespectsOffsets()
    {
        AvatarCropWidget crop;
        QVERIFY(crop.croppedImage().isNull());
        QImage source(400, 200, QImage::Format_ARGB32_Premultiplied);
        source.fill(Qt::red);
        {
            QPainter painter(&source);
            painter.fillRect(200, 0, 200, 200, Qt::blue);
        }
        QSignalSpy changed(&crop, &AvatarCropWidget::cropChanged);
        crop.setImage(source);
        QCOMPARE(changed.count(), 1);
        crop.setNormalizedOffset(QPointF(1, 0));
        const QImage left = crop.croppedImage();
        QCOMPARE(left.size(), QSize(256, 256));
        QCOMPARE(left.pixelColor(128, 128), QColor(Qt::red));
        QCOMPARE(left.pixelColor(0, 0).alpha(), 0);
        crop.setNormalizedOffset(QPointF(-1, 0));
        QCOMPARE(crop.croppedImage().pixelColor(128, 128), QColor(Qt::blue));
        crop.setZoomPercent(999);
        QCOMPARE(crop.zoomPercent(), 300);
        crop.setNormalizedOffset(QPointF(9, -9));
        QCOMPARE(crop.normalizedOffset(), QPointF(1, -1));
    }

    void wheelAccumulatesPartialStepsAndPreservesAvatarCenter()
    {
        FloatingPetWindow pet;
        pet.move(200, 100);
        const QPoint center = pet.mapToGlobal(QPoint(pet.width() / 2, 64));
        QSignalSpy resized(&pet, &FloatingPetWindow::sizeChanged);
        sendWheel(pet, 60);
        QCOMPARE(resized.count(), 0);
        sendWheel(pet, 60);
        QCOMPARE(resized.count(), 1);
        QCOMPARE(resized.first().first().toInt(), 140);
        QCOMPARE(pet.mapToGlobal(QPoint(pet.width() / 2, 70)), center);
        sendWheel(pet, 12000);
        QCOMPARE(resized.last().first().toInt(), 192);
        sendWheel(pet, -12000);
        QCOMPARE(resized.last().first().toInt(), 72);
    }

    void wheelOnlyScrollsWhileHistoryIsVisible()
    {
        FloatingPetWindow pet;
        pet.show();
        for (int i = 0; i < 10; ++i) {
            pet.appendTriggerRecord(QStringLiteral("12:34:56  Alpha · 规则 #%1\n%2")
                .arg(i).arg(QStringLiteral("历史记录详情\n").repeated(30)));
        }
        // A partial zoom gesture before opening history must not carry over after closing it.
        sendWheel(pet, 60);
        pet.toggleTriggerHistory();
        auto* history = pet.findChild<QTextBrowser*>(QStringLiteral("desktopPetHistoryBubble"));
        auto* scrollBar = history->verticalScrollBar();
        QTRY_VERIFY(scrollBar->maximum() > 0);
        const QSize size = pet.size();
        QSignalSpy resized(&pet, &FloatingPetWindow::sizeChanged);
        scrollBar->setValue(0);
        sendWheel(pet, -120);
        QVERIFY(scrollBar->value() > 0);
        sendWheel(pet, 120);
        QCOMPARE(scrollBar->value(), 0);

        const auto wheelOverHistory = [history](int delta) {
            QWidget* viewport = history->viewport();
            const QPoint point = viewport->rect().center();
            QWheelEvent event(QPointF(point), QPointF(viewport->mapToGlobal(point)),
                             QPoint{}, QPoint(0, delta), Qt::NoButton, Qt::NoModifier,
                             Qt::NoScrollPhase, false);
            QApplication::sendEvent(viewport, &event);
        };
        wheelOverHistory(-120);
        QVERIFY(scrollBar->value() > 0);
        scrollBar->setValue(scrollBar->maximum());
        wheelOverHistory(-120);
        sendWheel(pet, -120);
        QCOMPARE(scrollBar->value(), scrollBar->maximum());
        scrollBar->setValue(0);
        wheelOverHistory(120);
        sendWheel(pet, 120);
        QCOMPARE(scrollBar->value(), 0);
        QCOMPARE(pet.size(), size);
        QCOMPARE(resized.count(), 0);

        pet.toggleTriggerHistory();
        sendWheel(pet, 60);
        QCOMPARE(resized.count(), 0);
        sendWheel(pet, 60);
        QCOMPARE(resized.count(), 1);
        QCOMPARE(resized.first().first().toInt(), 140);
    }

    void messagesPreserveAvatarCenter_data()
    {
        QTest::addColumn<bool>("enabled");
        QTest::newRow("enabled") << true;
        QTest::newRow("temporarily-revealed") << false;
    }

    void messagesPreserveAvatarCenter()
    {
        QFETCH(bool, enabled);
        FloatingPetWindow pet;
        const QRect available = QGuiApplication::primaryScreen()->availableGeometry();
        pet.move(available.center().x() - pet.width() / 2, available.top() + 24);
        if (enabled) {
            pet.show();
        }
        const QPoint center = pet.mapToGlobal(QPoint(pet.width() / 2, 64));
        auto* timer = pet.findChild<QTimer*>();
        QVERIFY(timer);
        const QStringList messages{
            QStringLiteral("Alpha：条件已经满足"),
            QStringLiteral("Alpha、Beta、Gamma：条件已经满足，请切换账号处理。").repeated(4),
            QStringLiteral("Alpha、Beta：条件已经满足"),
            QStringLiteral("Alpha：条件已经满足")};
        const int initialWidth = pet.width();
        int maximumWidth = initialWidth;
        for (const QString& message : messages) {
            pet.showMessage(message);
            maximumWidth = qMax(maximumWidth, pet.width());
            QCOMPARE(pet.mapToGlobal(QPoint(pet.width() / 2, 64)), center);
        }
        QVERIFY(maximumWidth > initialWidth);
        QVERIFY(pet.width() < maximumWidth);
        timer->stop();
        QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
        QCOMPARE(pet.mapToGlobal(QPoint(pet.width() / 2, 64)), center);
        QCOMPARE(pet.isVisible(), enabled);
    }

    void messageFitsBubbleAndOnlyTemporarilyRevealsHiddenPet()
    {
        FloatingPetWindow pet;
        auto* bubble = pet.findChild<QLabel*>(QStringLiteral("desktopPetSpeechBubble"));
        QVERIFY(bubble);
        QSignalSpy autoHidden(&pet, &FloatingPetWindow::autoHiddenByMessage);
        QSignalSpy expired(&pet, &FloatingPetWindow::messageExpired);
        const QString message = QStringLiteral("这是需要完整显示的桌宠提示。").repeated(8);
        pet.showMessage(message);
        QVERIFY(pet.isVisible());
        QVERIFY(bubble->isVisible());
        QCOMPARE(bubble->text(), message);
        QVERIFY(bubble->height() >= bubble->heightForWidth(bubble->width()));
        QVERIFY(pet.mask().contains(bubble->geometry().center()));
        auto* timer = pet.findChild<QTimer*>();
        QVERIFY(timer);
        timer->stop();
        QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
        QVERIFY(!pet.isVisible());
        QCOMPARE(autoHidden.count(), 1);
        QCOMPARE(expired.count(), 1);

        pet.show();
        pet.showMessage(QStringLiteral("已启用的桌宠提示结束后继续显示"));
        timer->stop();
        QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
        QVERIFY(pet.isVisible());
        QVERIFY(!bubble->isVisible());
        QCOMPARE(autoHidden.count(), 1);
    }

    void clickShowsTenLatestRecordsInPetBubbleWithTimeOnly()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetSettingsStore store(directory.path());
        QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::green);
        QVERIFY(store.saveSourceImage(image));
        QVERIFY(store.save(QJsonObject{
            {QStringLiteral("enabled"), true},
            {QStringLiteral("localMessagesEnabled"), false},
            {QStringLiteral("triggerMessages"), QJsonObject{
                {QStringLiteral("1"), QStringLiteral("条件满足")}}}}));
        DesktopPetPage page(directory.path());
        ColorRule rule;
        rule.number = 1;
        rule.note = QStringLiteral("测试规则");
        page.setColorRules({rule});
        auto* pet = findPetWindow();
        QVERIFY(pet);
        auto* history = pet->findChild<QTextBrowser*>(QStringLiteral("desktopPetHistoryBubble"));
        QVERIFY(history);
        QVERIFY(!history->isWindow());
        const auto windowCount = QApplication::topLevelWidgets().size();
        const auto clickAvatar = [pet] {
            QTest::mouseClick(pet, Qt::LeftButton, Qt::NoModifier,
                              QPoint(pet->width() / 2, 64));
        };
        clickAvatar();
        QVERIFY(history->isVisible());
        QVERIFY(history->toPlainText().contains(QStringLiteral("暂无触发记录")));
        QCOMPARE(QApplication::topLevelWidgets().size(), windowCount);
        clickAvatar();
        QVERIFY(!history->isVisible());

        const QString before = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
        for (int i = 1; i <= 12; ++i) {
            page.showRuleMessage(1, QStringLiteral("EVE - Alpha%1").arg(i));
        }
        const QString after = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
        clickAvatar();
        QVERIFY(history->isVisible());
        QString text = history->toPlainText();
        QVERIFY(text.contains(QStringLiteral("最近 10 条")));
        QCOMPARE(text.count(QStringLiteral("规则 #1  测试规则")), 10);
        QVERIFY(!text.contains(QStringLiteral("Alpha1 ·")));
        QVERIFY(!text.contains(QStringLiteral("Alpha2 ·")));
        QVERIFY(text.indexOf(QStringLiteral("Alpha12 ·")) < text.indexOf(QStringLiteral("Alpha3 ·")));
        QVERIFY(text.contains(before) || text.contains(after));
        const QRegularExpression recordHeader(QStringLiteral("^\\d{2}:\\d{2}:\\d{2}  Alpha12 · 规则 #1  测试规则$"),
                                             QRegularExpression::MultilineOption);
        QVERIFY(recordHeader.match(text).hasMatch());
        QVERIFY(pet->mask().contains(history->geometry().center()));
        QVERIFY(!pet->findChild<QTimer*>()->isActive());

        // Even a rule without a notification message is recorded, and an open history updates live.
        page.showRuleMessage(2, QStringLiteral("EVE - Beta"));
        text = history->toPlainText();
        QCOMPARE(text.count(QStringLiteral("规则 #")), 10);
        QVERIFY(text.indexOf(QStringLiteral("Beta · 规则 #2")) < text.indexOf(QStringLiteral("Alpha12 ·")));
        QVERIFY(!text.contains(QStringLiteral("Alpha3 ·")));
        clickAvatar();
        QVERIFY(!history->isVisible());
        QVERIFY(pet->isVisible());
        clickAvatar();
        QCOMPARE(history->toPlainText(), text);
    }

    void historyReplacesMessageAndSurvivesBubbleExpiry()
    {
        FloatingPetWindow pet;
        pet.show();
        pet.appendTriggerRecord(QStringLiteral("12:34:56  Alpha · 规则 #1\n提醒"));
        pet.showMessage(QStringLiteral("临时提醒"));
        auto* speech = pet.findChild<QLabel*>(QStringLiteral("desktopPetSpeechBubble"));
        auto* history = pet.findChild<QTextBrowser*>(QStringLiteral("desktopPetHistoryBubble"));
        auto* timer = pet.findChild<QTimer*>();
        QVERIFY(speech->isVisible());
        pet.toggleTriggerHistory();
        QVERIFY(!speech->isVisible());
        QVERIFY(history->isVisible());
        QVERIFY(!timer->isActive());
        pet.showMessage(QStringLiteral("新提醒"));
        QVERIFY(history->isVisible());
        QVERIFY(!speech->isVisible());
        QVERIFY(!timer->isActive());
        pet.toggleTriggerHistory();
        pet.showMessage(QStringLiteral("新提醒"));
        QVERIFY(speech->isVisible());
        QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
        pet.toggleTriggerHistory();
        QVERIFY(history->toPlainText().contains(QStringLiteral("12:34:56  Alpha")));
        pet.hideByUser();
        QVERIFY(!history->isVisible());
    }

    void ruleMessagesMergeAccountsAndKeepDisabledSetting()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetSettingsStore store(directory.path());
        QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::green);
        QVERIFY(store.saveSourceImage(image));
        const QString message = QStringLiteral("条件已经满足");
        QVERIFY(store.save(QJsonObject{
            {QStringLiteral("enabled"), false},
            {QStringLiteral("triggerMessages"), QJsonObject{
                {QStringLiteral("1"), message}, {QStringLiteral("2"), message}}}}));
        {
            DesktopPetPage page(directory.path());
            ColorRule first;
            first.number = 1;
            ColorRule second;
            second.number = 2;
            page.setColorRules({first, second});
            auto* pet = findPetWindow();
            QVERIFY(pet);
            QVERIFY(!pet->isVisible());
            page.showRuleMessage(1, QStringLiteral("EVE - Alpha"));
            page.showRuleMessage(2, QStringLiteral("EVE - Beta"));
            page.showRuleMessage(1, QStringLiteral("EVE - Alpha"));
            auto* bubble = pet->findChild<QLabel*>(QStringLiteral("desktopPetSpeechBubble"));
            QVERIFY(bubble);
            QCOMPARE(bubble->text(), QStringLiteral("Alpha、Beta：条件已经满足"));
            auto* timer = pet->findChild<QTimer*>();
            QVERIFY(timer);
            timer->stop();
            QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
            QVERIFY(!pet->isVisible());
        }
        const auto saved = store.load();
        QVERIFY(saved.loaded);
        QVERIFY(!saved.settings.value(QStringLiteral("enabled")).toBool());
        QCOMPARE(saved.settings.value(QStringLiteral("triggerMessages")).toObject().size(), 2);
    }
};

QTEST_MAIN(DesktopPetWidgetsTest)
#include "desktop_pet_widgets_test.moc"
