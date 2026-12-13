#include <cstdint>
#include <cstring>
#include <cwchar>
#include <vector>

#include <QtTest>

#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QStyleOptionButton>
#include <QCalendarWidget>
#include <QColorDialog>
#include <QDateTimeEdit>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFrame>
#include <QGroupBox>
#include <QFile>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaPlayer>
#include <QMessageBox>
#include <QMenu>
#include <atomic>
#include <memory>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStyleHints>
#include <QVBoxLayout>
#include <QScopeGuard>
#include <QScreen>
#include <QSemaphore>
#include <QSet>
#include <QTabBar>
#include <QTabWidget>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTimer>
#include <QWheelEvent>

#include "config/app_config.h"
#include "runtime/audio_feedback_manager.h"
#include "features/replica/statistics_coordinator.h"
#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"
#include "ui/replica_restore_coordinator.h"
#include "app/activation_coordinator.h"
#include "ui/account_switch_controller.h"
#include "ui/configuration_persistence_coordinator.h"
#include "features/quick_switch/account_order.h"
#include "platform/window_catalog.h"
#include "runtime/window_color_logic_runtime.h"
#include "ui/logic_binding_runtime.h"
#include "features/color_rule/logic_binding_source.h"
#include "features/color_rule/logic_binding_plan.h"
#include "config/logic_migration.h"
#include "ui/pages/logic_list/logic_list_page.h"
#include "ui/pages/quick_switch/quick_function_keys_page.h"
#include "ui/pages/quick_switch/quick_switch_controller.h"
#include "ui/pages/quick_switch/quick_switch_page.h"
#include "ui/pages/home/home_page.h"
#include "features/quick_switch/quick_switch_service.h"
#include "ui/desktop_pet_page.h"
#include "ui/desktop_pet/floating_pet_window.h"
#include "ui/page_partition_page.h"
#include "ui/region_capture_controller.h"
#include "ui/display_region_preview.h"
#include "ui/replica_lifecycle_coordinator.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"
#include "ui/screen_region_capture_overlay.h"
#include "ui/theme.h"
#include "ui/pixel_color_editor.h"
#include "ui/pages/color_rule/color_rule_dialog.h"
#include "ui/pages/color_rule/color_rule_controller.h"
#include "ui/pages/color_rule/color_rule_page.h"
#include "ui/pages/color_rule/replica_choice_label.h"
#include "ui/pages/region_preset/region_preset_controller.h"
#include "ui/pages/region_preset/region_preset_page.h"
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
QWidget* visibleLayoutPreview(QScreen* screen = nullptr)
{
    for (auto* widget : QApplication::topLevelWidgets()) {
        if (widget->isVisible() && widget->objectName() == QStringLiteral("replicaLayoutPreview")
            && (!screen || widget->screen() == screen)) {
            return widget;
        }
    }
    return nullptr;
}

int logicDataRow(QTableWidget* table, int index)
{
    for (int row = 0; row < table->rowCount(); ++row) {
        if (qobject_cast<QCheckBox*>(table->cellWidget(row, 0)) && index-- == 0) { return row; }
    }
    return -1;
}


class ControlledLogicAudioChannel final : public AudioChannelBackend {
public:
    using AudioChannelBackend::AudioChannelBackend;
    quint64 attempt{};
    bool playFile(quint64 id, const QString&) override
    {
        attempt = id;
        emit playbackStarted(id);
        return true;
    }
    void stopPlayback() override {}
};

EveWindowInfo mockWindows[2]{};
std::uint32_t mockWindowCount = 0;
bool mockEnumerationFails = false;
int mockEnumerationCount = 0;

std::atomic_int mockActivationCount{0};
int mockCaptureWidth = 0;
int mockCaptureHeight = 0;
std::vector<QRgb> mockCaptureColors;

bool lastThumbnailVisible = true;
int mockSourceWidth = 1920;
int mockSourceHeight = 1080;
std::int32_t mockUpdateStatus = 0;
std::uintptr_t mockRejectedSource = 0;
int mockRecoveredSourceUpdates = 0;

std::uint32_t version() { return 3; }
std::int32_t enumerate(EveWindowInfo** items, std::uint32_t* count)
{
    ++mockEnumerationCount;
    if (mockEnumerationFails) {
        *items = nullptr;
        *count = 0;
        return -9;
    }
    *items = mockWindowCount == 0 ? nullptr : mockWindows;
    *count = mockWindowCount;
    return 0;
}
void freeList(EveWindowInfo*) {}
std::int32_t create(std::uintptr_t, std::uintptr_t source, std::uintptr_t* handle)
{
    *handle = source;
    return 0;
}
std::int32_t sourceSize(std::uintptr_t, std::int32_t* width, std::int32_t* height)
{
    *width = mockSourceWidth;
    *height = mockSourceHeight;
    return 0;
}
std::int32_t update(
    std::uintptr_t handle,
    EveRect,
    EveRect,
    std::uint8_t,
    std::int32_t visible)
{
    lastThumbnailVisible = visible != 0;
    if (mockRejectedSource != 0 && handle == mockRejectedSource) { return -9; }
    if (handle == 888 && mockUpdateStatus == 0) { ++mockRecoveredSourceUpdates; }
    return mockUpdateStatus;
}
std::int32_t destroy(std::uintptr_t) { return 0; }
std::int32_t activate(std::uintptr_t hwnd, std::uintptr_t* observedForegroundHwnd)
{
    ++mockActivationCount;
    *observedForegroundHwnd = hwnd;
    return 0;
}
std::int32_t capture(std::uintptr_t, std::int32_t* width, std::int32_t* height, std::uint8_t** pixels)
{
    if (mockCaptureWidth <= 0 || mockCaptureHeight <= 0 || mockCaptureColors.empty()) {
        return -2;
    }
    *width = mockCaptureWidth;
    *height = mockCaptureHeight;
    const auto rowBytes = static_cast<std::size_t>(mockCaptureWidth) * 4;
    auto* buffer = new std::uint8_t[rowBytes * static_cast<std::size_t>(mockCaptureHeight)];
    std::memcpy(buffer, mockCaptureColors.data(), rowBytes * static_cast<std::size_t>(mockCaptureHeight));
    *pixels = buffer;
    return 0;
}
void freePixels(std::uint8_t* pixels) { delete[] pixels; }

NativeFunctions functions()
{
    return {version, enumerate, freeList, create, sourceSize, update, destroy, activate, capture, freePixels};
}

void setMockWindow(int index, std::uintptr_t hwnd, const wchar_t* title)
{
    mockWindows[index].hwnd = hwnd;
    std::wmemcpy(mockWindows[index].title, title, std::wcslen(title) + 1);
}

AppConfig singleSamplingBindingConfig()
{
    AppConfig config;
    config.useGraphicsCapture = false;
    config.regionPresets = {{QStringLiteral("shared"), QRect(0, 0, 2, 1), 1500}};
    ColorRule rule;
    rule.number = 1;
    rule.windowConditions = {{QStringLiteral("红色"), ">=3", -1,
                              logicRegionPresetId(config.regionPresets.first())}};
    config.colorRules = {rule};
    LogicBindingConfig binding;
    binding.ruleNumber = rule.number;
    binding.sourceTitle = QStringLiteral("EVE - A");
    config.logicBindings = {binding};
    return config;
}

void bindGlobalRule(MainWindow& manager, ReplicaWindow* window, ColorRule rule)
{
    auto* runtime = manager.findChild<WindowColorLogicRuntime*>();
    const QString id = runtime->idForTarget(window->colorLogicTarget());
    rule.windowConditions = {rule.triggerCondition1};
    rule.windowConditions[0].replicaId = id;
    rule.targetReplicaId = id;
    runtime->configure({rule});
    runtime->attach(id, window->colorLogicTarget());
}

QString freshConfigPath()
{
    static QTemporaryDir tempDir;
    static int counter = 0;
    return tempDir.filePath(QStringLiteral("cache-%1").arg(++counter));
}

} // namespace

class MainWindowTest final : public QObject {
    Q_OBJECT

private slots:
    void mainWindowPlacementIsSavedBeforeClose()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NativeGateway gateway(functions());
        QRect previousFrame;
        {
            MainWindow manager(gateway, directory.path());
            manager.show();
            manager.resize(720, 480);
            manager.move(manager.screen()->availableGeometry().topLeft() + QPoint(30, 50));
            previousFrame = manager.frameGeometry();

            QFile file(directory.filePath(QStringLiteral("mainWindow.json")));
            QVERIFY(file.open(QIODevice::ReadOnly));
            const auto saved = QJsonDocument::fromJson(file.readAll()).object();
            QCOMPARE(saved.value(QStringLiteral("frame")).toArray(),
                     (QJsonArray{previousFrame.x(), previousFrame.y(),
                                 previousFrame.width(), previousFrame.height()}));
            file.close();
            manager.showMinimized();
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(QJsonDocument::fromJson(file.readAll()).object(), saved);
        }

        MainWindow restored(gateway, directory.path());
        restored.show();
        QCOMPARE(restored.frameGeometry(), previousFrame);
        QVERIFY(!restored.isMinimized());
    }

    void mainWindowPlacementFitsCurrentWorkArea_data()
    {
        QTest::addColumn<bool>("screenRemoved");
        QTest::newRow("changed-resolution") << false;
        QTest::newRow("disconnected-monitor") << true;
    }

    void mainWindowPlacementFitsCurrentWorkArea()
    {
        QFETCH(bool, screenRemoved);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto* target = QGuiApplication::primaryScreen();
        const QRect available = target->availableGeometry();
        const QSize previousSize = available.size() * 2;
        const QJsonObject saved{
            {QStringLiteral("frame"), QJsonArray{-1745, 440, previousSize.width() + 16, previousSize.height() + 40}},
            {QStringLiteral("clientWidth"), previousSize.width()},
            {QStringLiteral("clientHeight"), previousSize.height()},
            {QStringLiteral("workArea"), QJsonArray{-2800, -100, 2800, 1700}},
            {QStringLiteral("screenName"), screenRemoved ? QStringLiteral("Disconnected") : target->name()},
            {QStringLiteral("screenSerial"), screenRemoved ? QStringLiteral("Disconnected") : target->serialNumber()},
        };
        QFile file(directory.filePath(QStringLiteral("mainWindow.json")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write(QJsonDocument(saved).toJson()) > 0);
        file.close();

        NativeGateway gateway(functions());
        MainWindow restored(gateway, directory.path());
        restored.show();
        QCOMPARE(restored.screen(), target);
        QVERIFY(available.contains(restored.frameGeometry()));
        QCOMPARE(restored.frameGeometry().topLeft(), available.topLeft());
    }

    void desktopPetAccountSwitchStopsAllAccountRulesWithoutPersisting()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        config.regionPresets = {{"Area", QRect(0, 0, 2, 1)}};
        const auto regionId = logicRegionPresetId(config.regionPresets.first());
        ColorRule red; red.number = 1; red.targetReplicaId = regionId;
        red.windowConditions = {{QStringLiteral("红色"), ">=2", -1, regionId}};
        red.postTriggerAction = PostTriggerAction::ReverseWait;
        auto white = red; white.number = 2;
        white.windowConditions[0].pixel = QStringLiteral("白色");
        config.colorRules = {red, white};
        ReplicaConfig a; a.id = "pet-a"; a.sourceTitle = "EVE - A";
        a.capturedRegion = QRect(0, 0, 2, 1); a.visible = false;
        auto b = a; b.id = "pet-b"; b.sourceTitle = "EVE - B";
        config.replicas = {a, b};
        for (const auto& replica : config.replicas) {
            for (int number : {1, 2}) {
                LogicBindingConfig binding;
                binding.id = replica.id + QString::number(number);
                binding.ruleNumber = number;
                binding.sourceTitle = replica.sourceTitle;
                binding.windowIds.insert(regionId, replica.id);
                config.logicBindings.append(binding);
            }
        }
        config.quickSwitch.accounts = {{"EVE - A", "Alpha"}, {"EVE - Offline", ""}};
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 123, L"EVE - A"); setMockWindow(1, 456, L"EVE - B"); mockWindowCount = 2;
        const auto reset = qScopeGuard([] { mockWindowCount = 0; });
        NativeGateway gateway(functions());
        const auto findPet = []() -> FloatingPetWindow* {
            for (auto* widget : QApplication::topLevelWidgets()) {
                if (auto* pet = qobject_cast<FloatingPetWindow*>(widget)) { return pet; }
            }
            return nullptr;
        };
        const auto accountAction = [](QMenu* menu, const QString& title) -> QAction* {
            auto* accounts = menu->findChild<QMenu*>(QStringLiteral("desktopPetAccountLogicMenu"));
            if (!accounts) { return nullptr; }
            for (auto* action : accounts->actions()) {
                if (action->data().toString() == title) { return action; }
            }
            return nullptr;
        };
        {
            MainWindow manager(gateway, directory.path());
            auto* pet = findPet(); QVERIFY(pet);
            auto* runtime = manager.findChild<LogicBindingRuntime*>(); QVERIFY(runtime);
            const auto first = runtime->windowsForBinding("pet-a1");
            const auto second = runtime->windowsForBinding("pet-b1");
            QCOMPARE(first.size(), 1); QCOMPARE(second.size(), 1);
            QSignalSpy aTriggered(first.first(), &ReplicaWindow::colorLogicTriggered);
            QSignalSpy bTriggered(second.first(), &ReplicaWindow::colorLogicTriggered);
            std::unique_ptr<QMenu> menu(pet->buildContextMenu());
            auto* action = accountAction(menu.get(), "EVE - A"); QVERIFY(action);
            QCOMPARE(action->text(), QStringLiteral("Alpha（A）"));
            QVERIFY(action->isChecked());
            QVERIFY(accountAction(menu.get(), "EVE - Offline"));
            const auto readCache = [&] {
                QFile file(directory.filePath(QStringLiteral("replicas.json")));
                if (!file.open(QIODevice::ReadOnly)) { return QByteArray{}; }
                return file.readAll();
            };
            const auto before = readCache();
            QVERIFY(!before.isEmpty());
            QSignalSpy edits(&manager.services_.colorLogic, &ColorLogicCoordinator::bindingsEdited);
            action->trigger();
            QCOMPARE(edits.size(), 0);
            QCOMPARE(readCache(), before);
            QVERIFY(runtime->windowsForBinding("pet-a1").isEmpty());
            QVERIFY(runtime->windowsForBinding("pet-a2").isEmpty());
            emit first.first()->colorStatisticsChanged({10, 2, 2});
            QCOMPARE(aTriggered.size(), 0);
            emit second.first()->colorStatisticsChanged({10, 2, 2});
            QCOMPARE(bTriggered.size(), 2);
            menu.reset(pet->buildContextMenu());
            QVERIFY(!accountAction(menu.get(), "EVE - A")->isChecked());
            QVERIFY(accountAction(menu.get(), "EVE - B")->isChecked());
            manager.close();
        }
        AppConfig saved;
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        for (const auto& binding : saved.logicBindings) { QVERIFY(binding.enabled); }
        QFile cache(directory.filePath(QStringLiteral("replicas.json")));
        QVERIFY(cache.open(QIODevice::ReadOnly));
        auto object = QJsonDocument::fromJson(cache.readAll()).object();
        cache.close();
        QVERIFY(!object.contains(QStringLiteral("disabledColorLogicAccounts")));
        // Old versions' saved switches must also be ignored on startup.
        object.insert(QStringLiteral("disabledColorLogicAccounts"), QJsonArray{"EVE - A"});
        QVERIFY(cache.open(QIODevice::WriteOnly | QIODevice::Truncate));
        cache.write(QJsonDocument(object).toJson());
        cache.close();
        {
            MainWindow manager(gateway, directory.path());
            auto* runtime = manager.findChild<LogicBindingRuntime*>(); QVERIFY(runtime);
            QCOMPARE(runtime->windowsForBinding("pet-a1").size(), 1);
            auto* pet = findPet(); QVERIFY(pet);
            std::unique_ptr<QMenu> menu(pet->buildContextMenu());
            auto* action = accountAction(menu.get(), "EVE - A"); QVERIFY(action);
            QVERIFY(action->isChecked());
            const auto first = runtime->windowsForBinding("pet-a1");
            QCOMPARE(first.size(), 1);
            QSignalSpy triggered(first.first(), &ReplicaWindow::colorLogicTriggered);
            emit first.first()->colorStatisticsChanged({10, 2, 2});
            QCOMPARE(triggered.size(), 2);
            manager.close();
        }
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        QVERIFY(cache.open(QIODevice::ReadOnly));
        QVERIFY(!QJsonDocument::fromJson(cache.readAll()).object()
            .contains(QStringLiteral("disabledColorLogicAccounts")));
    }

    void desktopPetNotificationsUseCurrentQuickSwitchNickname()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString sourceTitle = QStringLiteral("EVE - Alpha");
        AppConfig config;
        config.quickSwitch.accounts = {{sourceTitle, QStringLiteral("采矿号")}};
        ColorRule rule;
        rule.number = 1;
        config.colorRules.append(rule);
        QVERIFY(JsonConfigStore(directory.path()).save(config));
        const DesktopPetSettingsStore petStore(directory.path());
        QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::green);
        QVERIFY(petStore.saveSourceImage(image));
        QVERIFY(petStore.save(QJsonObject{{QStringLiteral("triggerMessages"),
            QJsonObject{{QStringLiteral("1"), QStringLiteral("舰船作业已完成")}}}}));

        setMockWindow(0, 123, L"EVE - Alpha");
        mockWindowCount = 1;
        const auto reset = qScopeGuard([] { mockWindowCount = 0; });
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* replica = manager.createReplica();
        replica->selectSource({123, sourceTitle});

        QLabel* bubble = nullptr;
        FloatingPetWindow* pet = nullptr;
        for (auto* widget : QApplication::topLevelWidgets()) {
            if (auto* candidate = qobject_cast<FloatingPetWindow*>(widget)) {
                pet = candidate;
                bubble = pet->findChild<QLabel*>(QStringLiteral("desktopPetSpeechBubble"));
                break;
            }
        }
        QVERIFY(pet && bubble);
        emit replica->colorLogicTriggered(1);
        QCOMPARE(bubble->text(), QStringLiteral("采矿号：舰船作业已完成"));

        auto* nickname = manager.findChild<QLineEdit*>(QStringLiteral("accountNickname0"));
        QVERIFY(nickname);
        nickname->setText(QStringLiteral("  运输号  "));
        QVERIFY(QMetaObject::invokeMethod(nickname, "editingFinished"));
        emit replica->colorLogicNotificationRequested(1);
        QCOMPARE(bubble->text(), QStringLiteral("运输号：舰船作业已完成"));

        nickname->clear();
        QVERIFY(QMetaObject::invokeMethod(nickname, "editingFinished"));
        emit replica->colorLogicTriggered(1);
        QCOMPARE(bubble->text(), QStringLiteral("Alpha：舰船作业已完成"));
        pet->toggleTriggerHistory();
        const auto* history = pet->findChild<QTextBrowser*>(QStringLiteral("desktopPetHistoryBubble"));
        QVERIFY(history);
        QVERIFY(history->toPlainText().contains(QStringLiteral("采矿号 · 规则 #1")));
        QVERIFY(history->toPlainText().contains(QStringLiteral("运输号 · 规则 #1")));
        QVERIFY(history->toPlainText().contains(QStringLiteral("Alpha · 规则 #1")));
    }

    void cycleSwitchUsesOnlyOnlineMembersAndTracksNicknameChanges()
    {
        QList<WindowInfo> live{{3, "EVE - Charlie"}, {1, "EVE - Alpha"},
                               {4, "EVE - Delta"}, {2, "EVE - Bravo"}};
        WindowCatalog catalog([&] { return live; });
        QuickSwitchConfig config;
        config.accounts = {{"EVE - Alpha", "Zulu"}, {"EVE - Bravo", "Able"}};
        config.cycleGroups[0].members = {"EVE - Charlie", "EVE - Bravo", "EVE - Offline", "EVE - Alpha"};
        config.cycleGroups[1].members = {"EVE - Delta", "EVE - Alpha"};
        QList<quintptr> activated;
        AccountSwitchController accounts(
            [&](quintptr hwnd) { activated.append(hwnd); return hwnd; },
            [](quintptr) { return true; }, [](quint64) { return false; }, catalog, config);

        accounts.switchEveClient(true, 1); // No group preserves the catalog order.
        QCOMPARE(activated.takeLast(), quintptr{4});
        config.activeCycleGroup = 0;
        accounts.switchEveClient(true, 1); // Zulu wraps to Able.
        accounts.switchEveClient(false, 2);
        accounts.switchEveClient(true, 2); // Charlie has no nickname.
        accounts.switchEveClient(true, 4); // Outside the group.
        QCOMPARE(activated, (QList<quintptr>{2, 1, 3}));
        activated.clear();

        config.accounts[0].nickname = "Baker";
        accounts.switchEveClient(true, 2);
        config.cycleGroups[0].customOrder = true;
        accounts.switchEveClient(true, 1);
        accounts.switchEveClient(false, 1);
        config.activeCycleGroup = 1;
        accounts.switchEveClient(true, 1);
        live.removeAt(2); // Only Alpha remains online in group 2.
        accounts.switchEveClient(true, 1);
        config.activeCycleGroup = 3; // An empty enabled group must not fall back to all clients.
        accounts.switchEveClient(true, 1);
        QCOMPARE(activated, (QList<quintptr>{1, 3, 2, 4}));
    }

    void triggerHoldUsesAccountNamesAcrossGroupsAndConsumesEachPressOnce()
    {
        QList<WindowInfo> live{{4, "EVE - Delta"}, {2, "EVE - Bravo"},
                               {1, "EVE - Alpha"}, {3, "EVE - Charlie"}};
        WindowCatalog catalog([&] { return live; });
        QuickSwitchConfig config;
        config.activeCycleGroup = 0;
        config.cycleGroups[0].members = {"EVE - Bravo", "EVE - Delta"};
        config.accounts = {{"EVE - Charlie", "Zulu"}, {"EVE - Delta", "Able"}};
        quintptr foreground = 2;
        quint64 held = 1;
        QList<quintptr> activated;
        AccountSwitchController accounts(
            [&](quintptr hwnd) { activated.append(hwnd); foreground = hwnd; return hwnd; },
            [&](quintptr hwnd) { return hwnd == foreground; },
            [&](quint64 id) { return id == held; }, catalog, config);
        accounts.setAccountTriggers({{1, {"A"}}, {2, {"B"}}, {3, {"C"}}, {4, {"D"}}});
        accounts.beginTriggerSwitchHold(held, foreground);
        QVERIFY(activated.isEmpty());
        QTRY_COMPARE(activated, (QList<quintptr>{3}));
        accounts.setAccountTriggers({{1, {"A"}}, {4, {"D"}}});
        accounts.endTriggerSwitchHold(held, true, true, false, 2);
        QCOMPARE(activated.size(), 1);

        // A qualifying release can arrive before the UI timer, including after a delayed dispatch.
        accounts.beginTriggerSwitchHold(++held, foreground);
        accounts.endTriggerSwitchHold(held, true, true, false, foreground);
        QCOMPARE(activated.last(), quintptr{4});
        accounts.beginTriggerSwitchHold(++held, foreground);
        accounts.endTriggerSwitchHold(held, true, true, false, foreground);
        QCOMPARE(activated, (QList<quintptr>{3, 4, 1}));
    }

    void triggerHoldWaitsForEligibleAccountsAndRejectsCancelledOrStaleInput()
    {
        QList<WindowInfo> live{{1, "EVE - A"}, {2, "EVE - B"}, {3, "EVE - C"}};
        WindowCatalog catalog([&] { return live; });
        QuickSwitchConfig config;
        config.triggerSwitchRecentSeconds = 20;
        quintptr foreground = 1;
        quint64 held = 1;
        QList<quintptr> activated;
        AccountSwitchController accounts(
            [&](quintptr hwnd) { activated.append(hwnd); return hwnd; },
            [&](quintptr hwnd) { return hwnd == foreground; },
            [&](quint64 id) { return id == held; }, catalog, config);
        accounts.beginTriggerSwitchHold(held, foreground);
        QTRY_VERIFY(accounts.holdReady_);
        accounts.lastVisited_.insert(2, accounts.clock_.elapsed() - 11000);
        accounts.setAccountTriggers({{1, {"current"}}, {2, {"recent"}}, {3, {}}});
        QVERIFY(activated.isEmpty());
        accounts.setAccountTriggers({{2, {"recent"}}, {3, {"new"}}});
        accounts.setAccountTriggers({{3, {"again"}}});
        QCOMPARE(activated, (QList<quintptr>{3}));

        accounts.setAccountTriggers({{2, {"B"}}});
        accounts.lastVisited_.insert(2, accounts.clock_.elapsed() - 19400);
        accounts.beginTriggerSwitchHold(++held, foreground);
        QTRY_COMPARE(activated, (QList<quintptr>{3, 2}));
        accounts.lastVisited_.clear();
        accounts.beginTriggerSwitchHold(++held, foreground);
        accounts.endTriggerSwitchHold(held, false, true, false, foreground);
        accounts.beginTriggerSwitchHold(++held, foreground);
        accounts.endTriggerSwitchHold(held, true, true, true, foreground);
        accounts.beginTriggerSwitchHold(++held, foreground);
        accounts.setInputCaptureActive(true);
        accounts.setInputCaptureActive(false);
        accounts.endTriggerSwitchHold(held, true, true, false, foreground);
        accounts.beginTriggerSwitchHold(++held, foreground);
        foreground = 3;
        accounts.endTriggerSwitchHold(held, true, true, false, 1);
        accounts.beginTriggerSwitchHold(++held, foreground);
        accounts.endTriggerSwitchHold(held - 1, true, true, false, foreground);
        live.removeAt(1);
        accounts.endTriggerSwitchHold(held, true, true, false, foreground);
        QCOMPARE(activated.size(), 2);
    }

    void keyboardAndTriggerSwitchesUseTheWindowActivator()
    {
        const auto reset = qScopeGuard([count = mockWindowCount] { mockWindowCount = count; });
        mockWindowCount = 2;
        setMockWindow(0, 123, L"EVE - Alpha");
        setMockWindow(1, 456, L"EVE - Beta");
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* accounts = &manager.services_.accounts;
        accounts->isForeground_ = [](quintptr hwnd) { return hwnd == 123; };
        accounts->setAccountTriggers({{456, {"trigger"}}});
        const auto before = mockActivationCount.load();
        emit manager.services_.shortcuts.triggerSwitchHoldStarted(1, 123);
        emit manager.services_.shortcuts.triggerSwitchHoldEnded(1, true, true, false, 123);
        QCOMPARE(mockActivationCount.load(), before + 1);
        emit manager.services_.shortcuts.switchRequested(true, 123);
        QCOMPARE(mockActivationCount.load(), before + 2);
        QVERIFY(accounts->lastVisited_.contains(456));
    }

    void globalLogicKeepsAccountReasonsForTenSecondsAfterTrigger()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* a = manager.createReplica();
        auto* b = manager.createReplica();
        a->selectSource({123, QStringLiteral("EVE - A")});
        b->selectSource({456, QStringLiteral("EVE - B")});
        auto* runtime = manager.findChild<WindowColorLogicRuntime*>();
        auto* accounts = manager.findChild<AccountSwitchController*>();
        ColorRule first; first.number = 10; first.definitionNumber = 3;
        first.note = QStringLiteral("飘逸预警"); first.targetReplicaId = "reason-A";
        first.postTriggerAction = PostTriggerAction::ReverseWait;
        first.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, "reason-A"}};
        ColorRule second = first; second.number = 11; second.definitionNumber = 4;
        second.note = QStringLiteral("速度预警"); second.targetReplicaId = "reason-B";
        second.windowConditions[0].replicaId = "reason-B";
        runtime->configure({first, second});
        runtime->attach("reason-A", a->colorLogicTarget());
        runtime->attach("reason-B", b->colorLogicTarget());
        const auto& triggerLabels = accounts->triggers_;
        emit a->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggerLabels.value(123), QStringList{QStringLiteral("#3 飘逸预警")});
        emit b->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggerLabels.size(), 2);
        QCOMPARE(triggerLabels.value(456), QStringList{QStringLiteral("#4 速度预警")});
        emit a->colorStatisticsChanged({10, 0, 0});
        emit b->pixelStatisticsUnavailable();
        QCOMPARE(triggerLabels.size(), 2); // Feedback/condition ending does not erase the event.
        auto& history = runtime->accountTriggerHistory_;
        history.record(first, 123, runtime->clock_.elapsed() - AccountTriggerHistory::kRetentionMs + 1000);
        runtime->refreshAccountTriggers();
        QVERIFY(triggerLabels.contains(123));
        history.record(first, 123, runtime->clock_.elapsed() - AccountTriggerHistory::kRetentionMs);
        runtime->refreshAccountTriggers();
        QVERIFY(!triggerLabels.contains(123));
        QVERIFY(triggerLabels.contains(456));
        history.record(second, 456, runtime->clock_.elapsed() - AccountTriggerHistory::kRetentionMs);
        runtime->refreshAccountTriggers();
        QVERIFY(triggerLabels.isEmpty());
        manager.close();
    }

    void editorsKeepReplicaInputAvailable_data()
    {
        QTest::addColumn<int>("editor");
        QTest::newRow("color-rule") << 0;
        QTest::newRow("condition-color-picker") << 1;
        QTest::newRow("region-preset-name") << 2;
    }

    void editorsKeepReplicaInputAvailable()
    {
        QFETCH(int, editor);
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* replica = manager.createReplica();
        replica->selectSource({123, QStringLiteral("EVE - Alpha")});
        replica->setStatisticsInterval(0);
        manager.show();
        replica->show();
        QTest::qWait(30);

        bool found = false;
        bool windowModal = false;
        bool ownerBlocked = false;
        bool replicaEnabled = false;
        bool editorStayedOpen = false;
        const int before = mockActivationCount.load();
        QTimer::singleShot(0, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) { return; }
            found = true;
            windowModal = dialog->windowModality() == Qt::WindowModal;
#ifdef Q_OS_WIN
            // Offscreen WIds are platform-plugin identifiers, not Win32 HWNDs.
            if (QGuiApplication::platformName() == QStringLiteral("windows")) {
                const auto owner = reinterpret_cast<HWND>(manager.winId());
                const auto independent = reinterpret_cast<HWND>(replica->winId());
                ownerBlocked = IsWindow(owner) && !IsWindowEnabled(owner);
                replicaEnabled = IsWindow(independent) && IsWindowEnabled(independent);
            } else
#endif
            {
                ownerBlocked = windowModal
                    && dialog->windowHandle()->transientParent() == manager.windowHandle();
                replicaEnabled = replica->isEnabled();
            }
            // The QWindow overload follows Qt's window-system input routing.
            QTest::mouseClick(replica->windowHandle(), Qt::LeftButton,
                Qt::NoModifier, replica->rect().center());
            editorStayedOpen = dialog->isVisible();
            dialog->reject();
        });
        if (editor == 0) {
            QVERIFY(!promptColorRule(&manager, {}, {}, {}).has_value());
        } else if (editor == 1) {
            PixelColorEditor picker(QStringLiteral("蓝色"), &manager);
            picker.findChild<QPushButton*>(QStringLiteral("choosePixelColor"))->click();
            QCOMPARE(picker.selectedColor(), QStringLiteral("蓝色"));
        } else {
            AppConfig config;
            config.regionPresets = {{QStringLiteral("Original"), QRect(0, 0, 10, 10)}};
            RegionPresetController controller(config.regionPresets,
                [&](int row, const QString& name) { return renameRegionPreset(config, row, name); }, &manager);
            controller.renameRegionPresetAt(0);
            QCOMPARE(config.regionPresets.first().name, QStringLiteral("Original"));
        }
        QVERIFY(found);
        QVERIFY(windowModal);
        QVERIFY(ownerBlocked);
        QVERIFY(replicaEnabled);
        QVERIFY(editorStayedOpen);
        QTRY_COMPARE(mockActivationCount.load(), before + 1);
    }

    void logicSourcesResolveByProcessAndAccountAfterRestart()
    {
        LogicBindingConfig binding;
        binding.sourceTitle = QStringLiteral("EVE - Alice");
        binding.sourceProcessName = QStringLiteral("EXEFILE.EXE");
        QList<WindowInfo> sources{{123, binding.sourceTitle, "unrelated.exe"},
            {456, QStringLiteral("EVE - Bob"), "exefile.exe"},
            {789, binding.sourceTitle, "exefile.exe"}};
        const auto* resolved = resolveLogicBindingSource(binding, sources);
        QVERIFY(resolved);
        QCOMPARE(resolved->hwnd, std::uintptr_t{789});
        sources[2].hwnd = 999; // Same process and account, new game session.
        resolved = resolveLogicBindingSource(binding, sources);
        QVERIFY(resolved);
        QCOMPARE(resolved->hwnd, std::uintptr_t{999});
        sources.append({1000, binding.sourceTitle, "exefile.exe"});
        QVERIFY(!resolveLogicBindingSource(binding, sources)); // Ambiguous account, never guess.
        sources.removeLast();
        sources.removeLast();
        QVERIFY(!resolveLogicBindingSource(binding, sources)); // Matching title in another process is insufficient.
    }

    void whiteThemeCheckBoxMarks()
    {
        QCheckBox check(QStringLiteral("保留到托盘"));
        check.setStyleSheet(appStyleSheet(AppTheme::White));
        check.ensurePolished();
        check.resize(check.sizeHint());
        QStyleOptionButton option;
        option.initFrom(&check);
        const QRect indicator = check.style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, &check);
        QVERIFY(indicator.width() >= 16 && indicator.height() >= 16);
        for (bool enabled : {true, false}) {
            check.setEnabled(enabled);
            for (auto state : {Qt::Unchecked, Qt::Checked, Qt::PartiallyChecked}) {
                check.setCheckState(state);
                QImage image(check.size(), QImage::Format_RGB32);
                check.render(&image);
                const auto sample = [&](int x, int y) {
                    return image.pixelColor(indicator.left() + x * indicator.width() / 16,
                                            indicator.top() + y * indicator.height() / 16);
                };
                if (state == Qt::Unchecked) {
                    QCOMPARE(sample(8, 8), QColor(enabled ? "#FFFFFF" : "#EDF1F5"));
                    QCOMPARE(sample(0, 8), QColor(enabled ? "#536579" : "#AABAC8"));
                } else {
                    const QColor fill(enabled ? "#126496" : "#536579");
                    QCOMPARE(sample(4, 4), fill);
                    // The tick dips below the centre line. The partial mark stays horizontal.
                    QCOMPARE(sample(6, 11).lightness() > 220, state == Qt::Checked);
                    QCOMPARE(sample(12, 8).lightness() > 220, state == Qt::PartiallyChecked);
                }
            }
        }
    }

    void dialogContrast_data()
    {
        QTest::addColumn<Qt::ColorScheme>("scheme");
        QTest::newRow("light") << Qt::ColorScheme::Light;
        QTest::newRow("dark") << Qt::ColorScheme::Dark;
    }

    void dialogContrast()
    {
        QFETCH(Qt::ColorScheme, scheme);
        auto* hints = QGuiApplication::styleHints();
        const bool light = scheme == Qt::ColorScheme::Light;
        applyAppTheme(light ? AppTheme::White : AppTheme::Black);
        const auto resetScheme = qScopeGuard([hints] { hints->unsetColorScheme(); });
        if (QGuiApplication::platformName() == QStringLiteral("windows")) {
            QTRY_COMPARE(hints->colorScheme(), scheme);
        }
        QWidget host;

        QInputDialog input(&host);
        input.setLabelText(QStringLiteral("预设名称"));
        QMessageBox message(QMessageBox::Warning, QStringLiteral("提示"), QStringLiteral("配置未保存"),
                            QMessageBox::Ok, &host);
        message.setOption(QMessageBox::Option::DontUseNativeDialog);
        QColorDialog color(&host);
        color.setOption(QColorDialog::DontUseNativeDialog);
        QFileDialog file(&host);
        file.setOption(QFileDialog::DontUseNativeDialog);
        for (QDialog* dialog : QList<QDialog*>{&input, &message, &color, &file}) {
            dialog->ensurePolished();
            QVERIFY2(dialog->grab().toImage().pixelColor(1, 1) == QColor(light ? "#F3F6FA" : "#0C151D"),
                     dialog->metaObject()->className());
            for (auto* label : dialog->findChildren<QLabel*>()) {
                if (!label->text().isEmpty()) {
                    QCOMPARE(label->palette().color(QPalette::WindowText), QColor(light ? "#243446" : "#E8F0F5"));
                }
            }
        }

        QDialog dialog(&host);
        QVBoxLayout layout(&dialog);
        QComboBox combo;
        combo.addItems({QStringLiteral("甲"), QStringLiteral("乙")});
        QListWidget list;
        list.addItems({QStringLiteral("可用"), QStringLiteral("已添加")});
        list.item(1)->setFlags(list.item(1)->flags() & ~Qt::ItemIsEnabled);
        QCalendarWidget calendar;
        layout.addWidget(&combo);
        layout.addWidget(&list);
        layout.addWidget(&calendar);
        dialog.show();
        combo.showPopup();
        for (auto* view : {combo.view(), static_cast<QAbstractItemView*>(&list),
                           calendar.findChild<QAbstractItemView*>()}) {
            QVERIFY(view);
            const auto colors = view->viewport()->palette();
            QCOMPARE(colors.color(QPalette::Base), QColor(light ? "#FFFFFF" : "#0F1B24"));
            QCOMPARE(colors.color(QPalette::Text), QColor(light ? "#243446" : "#E8F0F5"));
            QCOMPARE(colors.color(QPalette::Highlight), QColor(light ? "#C5E2F4" : "#1D5C76"));
            QCOMPARE(colors.color(QPalette::HighlightedText), QColor(light ? "#14263A" : "#F4F8FA"));
        }
        combo.hidePopup();
    }

    void logicListChoosesRuleAndAccounts_data()
    {
        QTest::addColumn<QString>("mode");
        for (const auto* mode : {"single", "all", "cancel", "no-accounts", "no-rules", "switch"}) {
            QTest::newRow(mode) << QString::fromLatin1(mode);
        }
    }

    void logicListChoosesRuleAndAccounts()
    {
        QFETCH(QString, mode);
        LogicListPage page;
        auto light = page.palette();
        light.setColor(QPalette::Window, Qt::white);
        light.setColor(QPalette::Base, Qt::white);
        page.setPalette(light);
        page.setStyleSheet(appStyleSheet(AppTheme::Black));
        ColorRule first; first.number = 7; first.note = QStringLiteral("告警");
        ColorRule second; second.number = 8;
        const QList<WindowInfo> sources{{123, "EVE - A"}, {456, "EVE - B"}};
        LogicBindingConfig existing; existing.ruleNumber = 8;
        existing.sourceTitle = sources[0].title; existing.enabled = false;
        page.setConfiguration(mode == "no-rules" ? QList<ColorRule>{} : QList<ColorRule>{first, second},
            {existing}, mode == "no-accounts" ? QList<WindowInfo>{} : sources, {});
        page.show();
        QVERIFY(!page.findChild<QComboBox*>(QStringLiteral("logicDefinitionChoice")));
        auto* add = page.findChild<QPushButton*>(QStringLiteral("addLogicBinding"));
        QVERIFY(add);
        QSignalSpy batch(&page, &LogicListPage::addForSourcesRequested);
        bool dialogSeen = false;
        QTimer::singleShot(0, &page, [&] {
            auto* dialog = page.findChild<QDialog*>(QStringLiteral("logicSourceSelectionDialog"));
            if (!dialog) { return; }
            const auto close = qScopeGuard([dialog] { if (dialog->isVisible()) { dialog->reject(); } });
            dialogSeen = true;
            auto* rules = dialog->findChild<QComboBox*>(QStringLiteral("logicDefinitionChoice"));
            auto* choices = dialog->findChild<QListWidget*>(QStringLiteral("logicSourceChoices"));
            auto* all = dialog->findChild<QCheckBox*>(QStringLiteral("selectAllLogicSources"));
            auto* buttons = dialog->findChild<QDialogButtonBox*>();
            QVERIFY(rules && choices && all && buttons);
            if (mode == "single") {
                const auto dialogImage = dialog->grab().toImage();
                QCOMPARE(dialogImage.pixelColor(1, 1), QColor(QStringLiteral("#0C151D")));
                const auto listImage = choices->viewport()->grab().toImage();
                QCOMPARE(listImage.pixelColor(listImage.width() / 2, listImage.height() - 2),
                         QColor(QStringLiteral("#0F1B24")));
            }
            auto* ok = buttons->button(QDialogButtonBox::Ok);
            QVERIFY(!ok->isEnabled());
            if (mode == "no-accounts" || mode == "no-rules") {
                QVERIFY(!all->isEnabled());
                return;
            }
            QCOMPARE(rules->currentData().toInt(), 7);
            QCOMPARE(choices->count(), 2);
            if (mode == "single") {
                choices->item(1)->setCheckState(Qt::Checked);
            } else {
                if (mode == "switch") {
                    choices->item(0)->setCheckState(Qt::Checked);
                    rules->setCurrentIndex(rules->findData(8));
                    QVERIFY(!(choices->item(0)->flags() & Qt::ItemIsEnabled));
                    QVERIFY(!ok->isEnabled());
                }
                all->click();
            }
            QVERIFY(ok->isEnabled());
            buttons->button(mode == "cancel" ? QDialogButtonBox::Cancel : QDialogButtonBox::Ok)->click();
        });
        QTest::mouseClick(add, Qt::LeftButton);
        QVERIFY(dialogSeen);
        const bool accepted = mode == "single" || mode == "all" || mode == "switch";
        QCOMPARE(batch.size(), accepted ? 1 : 0);
        if (accepted) {
            QCOMPARE(batch.first()[0].toInt(), mode == "switch" ? 8 : 7);
            QCOMPARE(batch.first()[1].value<QList<WindowInfo>>(), mode == "all" ? sources : QList<WindowInfo>{sources[1]});
        }
    }

    void logicListBatchAdditionBindsAndPersistsEachAccount()
    {
        QTemporaryDir directory;
        AppConfig config;
        config.regionPresets = {{QStringLiteral("护盾"), QRect(0, 0, 2, 1)}};
        const auto preset = logicRegionPresetId(config.regionPresets.first());
        ColorRule rule; rule.number = 1; rule.targetReplicaId = preset;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, preset}};
        config.colorRules = {rule};
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 123, L"EVE - A"); setMockWindow(1, 456, L"EVE - B"); mockWindowCount = 2;
        NativeGateway gateway(functions());
        {
            MainWindow manager(gateway, directory.path());
            auto* page = manager.findChild<LogicListPage*>(); QVERIFY(page);
            QSignalSpy edits(&manager.services_.colorLogic, &ColorLogicCoordinator::bindingsEdited);
            emit page->addForSourcesRequested(1, {{123, "EVE - A"}, {456, "EVE - B"}, {789, "EVE - A", "EXEFILE.EXE"}});
            QCOMPARE(edits.size(), 1);
            emit page->addForSourcesRequested(1, {{123, "EVE - A"}});
            QCOMPARE(edits.size(), 1);
            QCoreApplication::processEvents();
            auto* table = page->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
            QCOMPARE(table->rowCount(), 4);
            auto* firstSource = qobject_cast<QComboBox*>(table->cellWidget(logicDataRow(table, 0), 2));
            QVERIFY(firstSource);
            const auto id = firstSource->objectName().mid(QStringLiteral("logicBindingSource_").size());
            emit page->sourceChanged(id, {456, "EVE - B"});
            QCOMPARE(edits.size(), 1);
            QCoreApplication::processEvents();
            QCOMPARE(table->rowCount(), 4);
            auto* remove = qobject_cast<QPushButton*>(table->cellWidget(logicDataRow(table, 1), 4));
            QVERIFY(remove);
            remove->click();
            QCoreApplication::processEvents();
            QCOMPARE(table->rowCount(), 2);
            emit page->addForSourcesRequested(1, {{456, "EVE - B"}});
            QCOMPARE(edits.size(), 3);
            QCoreApplication::processEvents();
            QCOMPARE(table->rowCount(), 4);
            for (int row = 0; row < 2; ++row) {
                QVERIFY(table->item(logicDataRow(table, row), 3)->text().contains(QStringLiteral("已绑定")));
            }
            manager.close();
        }
        mockWindowCount = 0;
        AppConfig saved; QVERIFY2(store.load(saved, &error), qPrintable(error));
        QCOMPARE(saved.logicBindings.size(), 2);
        QCOMPARE(saved.replicas.size(), 2);
        QVERIFY(saved.logicBindings[0].id != saved.logicBindings[1].id);
        for (int i = 0; i < 2; ++i) {
            QCOMPARE(saved.logicBindings[i].ruleNumber, 1);
            QCOMPARE(saved.logicBindings[i].sourceProcessName, QStringLiteral("exefile.exe"));
            QCOMPARE(saved.logicBindings[i].sourceTitle, i == 0 ? QStringLiteral("EVE - A") : QStringLiteral("EVE - B"));
            QCOMPARE(saved.logicBindings[i].windowIds.size(), 1);
        }
    }

    void gameProcessChangesPreserveExistingLogicState()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* first = manager.createReplica();
        auto* existing = manager.createReplica();
        const WindowInfo sourceA{123, "EVE - A"};
        const WindowInfo sourceB{456, "EVE - B"};
        first->selectSource(sourceA); existing->selectSource(sourceB);
        first->setStatisticsInterval(1500); existing->setStatisticsInterval(1500);
        ReplicaConfig templateWindow; templateWindow.id = "template";
        templateWindow.capturedRegion = QRect(0, 0, 2, 1);
        ColorRule rule; rule.number = 7;
        rule.windowConditions = {{QStringLiteral("红色"), ">=2", -1, "template"}};
        rule.postTriggerAction = PostTriggerAction::ReverseWait;
        LogicBindingConfig a; a.id = "a"; a.ruleNumber = 7; a.sourceTitle = sourceA.title;
        a.windowIds.insert("template", "first");
        auto b = a; b.id = "b"; b.sourceTitle = sourceB.title;
        b.windowIds.insert("template", "existing");
        auto* runtime = manager.findChild<LogicBindingRuntime*>();
        QSignalSpy triggered(existing, &ReplicaWindow::colorLogicTriggered);
        const QHash<QString, ReplicaWindow*> replicas{{"first", first}, {"existing", existing}};
        const auto configure = [&](const QList<WindowInfo>& sources, bool force = false) {
            runtime->configure({rule}, {a, b}, {templateWindow}, WindowSnapshot{sources, true}, replicas, force);
        };
        configure({sourceB});
        emit existing->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
        // A failed refresh cannot discover A from stale data or rearm B.
        runtime->configure({rule}, {a, b}, {templateWindow}, WindowSnapshot{{sourceA}, false}, replicas, true);
        QVERIFY(runtime->windowsForBinding(a.id).isEmpty());
        QCOMPARE(runtime->windowsForBinding(b.id), QList<ReplicaWindow*>{existing});
        emit existing->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
        configure({sourceA, sourceB}); // Earlier binding becomes available and shifts list positions.
        emit existing->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
        configure({sourceB}); // Earlier game process closes.
        emit existing->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
        configure({sourceB, sourceA}, true);
        emit existing->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
        emit existing->colorStatisticsChanged({10, 0, 0});
        emit existing->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 2); // A real false-to-true edge still triggers.
        manager.close();
    }

    void logicInstancesShareOneSourceAndRemainIndependent()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        ReplicaConfig a; a.id = "A"; a.capturedRegion = QRect(0, 0, 2, 1); a.visible = false;
        ReplicaConfig b; b.id = "B"; b.capturedRegion = QRect(2, 0, 2, 1); b.visible = false;
        config.replicas = {a, b};
        config.regionPresets = {{QStringLiteral("护盾"), a.capturedRegion}, {QStringLiteral("本地"), b.capturedRegion}};
        ColorRule rule; rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, "A"},
            {QStringLiteral("白色"), QStringLiteral("<2"), -1, "B"}};
        rule.targetReplicaId = "A"; rule.postTriggerAction = PostTriggerAction::ReverseWait;
        config.colorRules = {rule};
        LogicBindingConfig x; x.id = "X"; x.ruleNumber = 1; x.sourceTitle = QStringLiteral("EVE - A");
        LogicBindingConfig y = x; y.id = "Y"; y.sourceTitle = QStringLiteral("EVE - B");
        config.logicBindings = {x, y};
        setMockWindow(0, 123, L"EVE - A"); setMockWindow(1, 456, L"EVE - B"); mockWindowCount = 2;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        NativeGateway gateway(functions());
        {
            MainWindow manager(gateway, directory.path());
            auto* runtime = manager.findChild<LogicBindingRuntime*>();
            const auto first = runtime->windowsForBinding("X");
            const auto second = runtime->windowsForBinding("Y");
            QCOMPARE(first.size(), 2); QCOMPARE(second.size(), 2);
            ReplicaWindow* xa = nullptr; ReplicaWindow* xb = nullptr;
            ReplicaWindow* ya = nullptr; ReplicaWindow* yb = nullptr;
            for (auto* window : first) {
                QCOMPARE(window->source()->hwnd, std::uintptr_t{123});
                if (window->capturedRegion() == std::optional<QRect>(a.capturedRegion)) { xa = window; } else { xb = window; }
            }
            for (auto* window : second) {
                QCOMPARE(window->source()->hwnd, std::uintptr_t{456});
                if (window->capturedRegion() == std::optional<QRect>(a.capturedRegion)) { ya = window; } else { yb = window; }
            }
            QVERIFY(xa && xb && ya && yb);
            QSignalSpy firstTriggered(xa, &ReplicaWindow::colorLogicTriggered);
            QSignalSpy secondTriggered(ya, &ReplicaWindow::colorLogicTriggered);
            emit xa->colorStatisticsChanged({10, 2, 0});
            emit yb->colorStatisticsChanged({10, 0, 1});
            QCOMPARE(firstTriggered.size(), 0); // Samples from different instances cannot combine.
            QCOMPARE(secondTriggered.size(), 0);
            emit xb->colorStatisticsChanged({10, 0, 1});
            QCOMPARE(firstTriggered.size(), 1);
            QCOMPARE(firstTriggered.first()[0].toInt(), 1);
            emit ya->colorStatisticsChanged({10, 2, 0});
            QCOMPARE(secondTriggered.size(), 1);
            QCOMPARE(secondTriggered.first()[0].toInt(), 1);
            emit xa->colorStatisticsChanged({10, 2, 0});
            QCOMPARE(firstTriggered.size(), 1);
            QCOMPARE(secondTriggered.size(), 1);
            manager.close();
        }
        AppConfig saved;
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        migrateLogicRegionReferences(config);
        QCOMPARE(saved.colorRules.first(), config.colorRules.first());
        QCOMPARE(saved.logicBindings.size(), config.logicBindings.size());
        for (int i = 0; i < saved.logicBindings.size(); ++i) {
            auto binding = saved.logicBindings[i];
            QCOMPARE(binding.windowIds.size(), 2);
            binding.windowIds.clear();
            QCOMPARE(binding, config.logicBindings[i]);
        }
        QCOMPARE(saved.replicas.size(), 4); // Reuse the two unbound windows for the first source.
        mockWindowCount = 0;
    }

    void logicListBindsAllTemplateWindowsBySelectingOneSource()
    {
        QTemporaryDir directory;
        AppConfig config;
        ReplicaConfig replica; replica.id = "template"; replica.capturedRegion = QRect(0, 0, 2, 1); replica.visible = false;
        config.replicas = {replica}; config.regionPresets = {{QStringLiteral("护盾"), replica.capturedRegion}};
        ColorRule rule; rule.number = 1; rule.note = QStringLiteral("告警"); rule.targetReplicaId = replica.id;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, replica.id}};
        config.colorRules = {rule};
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 123, L"EVE - A"); mockWindowCount = 1;
        NativeGateway gateway(functions()); MainWindow manager(gateway, directory.path());
        auto* page = manager.findChild<LogicListPage*>(); QVERIFY(page);
        QTimer::singleShot(0, page, [page] {
            auto* dialog = page->findChild<QDialog*>(QStringLiteral("logicSourceSelectionDialog"));
            dialog->findChild<QCheckBox*>(QStringLiteral("selectAllLogicSources"))->click();
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        page->findChild<QPushButton*>(QStringLiteral("addLogicBinding"))->click();
        QCoreApplication::processEvents();
        auto* table = page->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
        QCOMPARE(table->rowCount(), 2);
        QVERIFY(table->item(logicDataRow(table, 0), 3)->text().contains(QStringLiteral("已绑定")));
        manager.close();
        AppConfig saved; QVERIFY2(store.load(saved, &error), qPrintable(error));
        QCOMPARE(saved.logicBindings.size(), 1);
        QCOMPARE(saved.logicBindings.first().sourceTitle, QStringLiteral("EVE - A"));
        QCOMPARE(saved.colorRules.first().windowConditions.first().replicaId, logicRegionPresetId(saved.regionPresets.first()));
        mockWindowCount = 0;
    }

    void logicListFiltersBySourceAndLogicAndKeepsOriginalSourceData()
    {
        LogicListPage page;
        ColorRule warning; warning.number = 1; warning.note = QStringLiteral("飘逸预警");
        ColorRule reverse; reverse.number = 2; reverse.note = QStringLiteral("反预警");
        LogicBindingConfig a; a.id = "a"; a.ruleNumber = 1; a.sourceTitle = "EVE - Alice";
        LogicBindingConfig b = a; b.id = "b"; b.ruleNumber = 2;
        LogicBindingConfig c = a; c.id = "c"; c.sourceTitle = "EVE - Bob";
        LogicBindingConfig unbound = a; unbound.id = "unbound"; unbound.sourceTitle.clear();
        const QList<LogicBindingConfig> bindings{a, b, c, unbound};
        const QList<WindowInfo> sources{{123, a.sourceTitle}, {456, c.sourceTitle}};
        page.setConfiguration({warning, reverse}, bindings, sources, {});
        auto* table = page.findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
        auto* sourceFilter = page.findChild<QComboBox*>(QStringLiteral("logicSourceFilter"));
        auto* logicFilter = page.findChild<QComboBox*>(QStringLiteral("logicNameFilter"));
        QVERIFY(sourceFilter); QVERIFY(logicFilter);
        auto* source = qobject_cast<QComboBox*>(table->cellWidget(logicDataRow(table, 0), 2)); QVERIFY(source);
        QCOMPARE(source->currentText(), QStringLiteral("Alice"));
        QVERIFY(!source->currentText().contains(QStringLiteral("EVE - ")));
        QCOMPARE(source->currentData().value<WindowInfo>().title, a.sourceTitle);
        QVERIFY(!(source->model()->flags(source->model()->index(2, 0)) & Qt::ItemIsEnabled));
        source = qobject_cast<QComboBox*>(table->cellWidget(logicDataRow(table, 1), 2));
        QVERIFY(source->model()->flags(source->model()->index(2, 0)) & Qt::ItemIsEnabled);
        QSignalSpy changed(&page, &LogicListPage::sourceChanged);
        source->setCurrentIndex(2); emit source->activated(2);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first()[0].toString(), b.id);
        QCOMPARE(changed.first()[1].value<WindowInfo>().title, c.sourceTitle);
        QCOMPARE(sourceFilter->itemText(sourceFilter->findData(a.sourceTitle)), QStringLiteral("Alice"));
        sourceFilter->setCurrentIndex(sourceFilter->findData(a.sourceTitle));
        QVERIFY(!table->isRowHidden(logicDataRow(table, 0))); QVERIFY(!table->isRowHidden(logicDataRow(table, 1))); QVERIFY(table->isRowHidden(logicDataRow(table, 2)));
        logicFilter->setCurrentIndex(logicFilter->findData(2));
        QVERIFY(table->isRowHidden(logicDataRow(table, 0))); QVERIFY(!table->isRowHidden(logicDataRow(table, 1)));
        page.setConfiguration({warning, reverse}, bindings, {}, {{"a", QStringLiteral("失联")}});
        QCOMPARE(sourceFilter->currentData().toString(), a.sourceTitle);
        QCOMPARE(logicFilter->currentData().toInt(), 2);
        QVERIFY(table->isRowHidden(logicDataRow(table, 0))); QVERIFY(!table->isRowHidden(logicDataRow(table, 1)));
        source = qobject_cast<QComboBox*>(table->cellWidget(logicDataRow(table, 0), 2));
        QCOMPARE(source->currentText(), QStringLiteral("暂未找到 · Alice"));
        page.findChild<QPushButton*>(QStringLiteral("resetLogicFilters"))->click();
        for (int row = 0; row < table->rowCount(); ++row) { QVERIFY(!table->isRowHidden(row)); }
        sourceFilter->setCurrentIndex(sourceFilter->findData(QStringLiteral("")));
        QVERIFY(table->isRowHidden(logicDataRow(table, 0))); QVERIFY(!table->isRowHidden(logicDataRow(table, 3)));
        sourceFilter->setCurrentIndex(0);
        logicFilter->setCurrentIndex(logicFilter->findData(1));
        QVERIFY(!table->isRowHidden(logicDataRow(table, 0))); QVERIFY(table->isRowHidden(logicDataRow(table, 1))); QVERIFY(!table->isRowHidden(logicDataRow(table, 2)));
        page.setConfiguration({warning}, {a}, sources, {});
        QCOMPARE(logicFilter->currentData().toInt(), 1);
        QVERIFY(!table->isRowHidden(logicDataRow(table, 0)));
    }

    void logicListGroupsCollapseAndRetainStateAcrossRefresh()
    {
        LogicListPage page;
        ColorRule warning; warning.number = 1;
        ColorRule reverse; reverse.number = 2;
        LogicBindingConfig a; a.id = "a"; a.ruleNumber = 1; a.sourceTitle = "EVE - Alice";
        LogicBindingConfig b = a; b.id = "b"; b.ruleNumber = 2;
        LogicBindingConfig c = a; c.id = "c"; c.sourceTitle = "EVE - Bob";
        const QList<LogicBindingConfig> bindings{c, a, b};
        const QList<WindowInfo> sources{{123, a.sourceTitle}, {456, c.sourceTitle}};
        page.setConfiguration({warning, reverse}, bindings, sources, {});
        auto* table = page.findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
        QCOMPARE(table->rowCount(), 5);
        auto* alice = qobject_cast<QPushButton*>(table->cellWidget(0, 0));
        auto* bob = qobject_cast<QPushButton*>(table->cellWidget(3, 0));
        QVERIFY(alice); QVERIFY(bob);
        QVERIFY(alice->text().contains(QStringLiteral("Alice · 2 条逻辑")));
        QVERIFY(bob->text().contains(QStringLiteral("Bob · 1 条逻辑")));
        alice->click();
        QVERIFY(!table->isRowHidden(0));
        QVERIFY(table->isRowHidden(1)); QVERIFY(table->isRowHidden(2));
        QVERIFY(!table->isRowHidden(4));
        auto* filter = page.findChild<QComboBox*>(QStringLiteral("logicNameFilter"));
        filter->setCurrentIndex(filter->findData(2));
        QVERIFY(alice->text().contains(QStringLiteral("1 条逻辑")));
        QVERIFY(table->isRowHidden(3)); QVERIFY(table->isRowHidden(4));
        // Status updates and a temporarily missing source must not expand a group.
        page.setConfiguration({warning, reverse}, bindings, {}, {{"a", QStringLiteral("失联")}});
        QVERIFY(table->isRowHidden(1)); QVERIFY(table->isRowHidden(2));
        alice = qobject_cast<QPushButton*>(table->cellWidget(0, 0));
        alice->click();
        QVERIFY(table->isRowHidden(1)); QVERIFY(!table->isRowHidden(2));
        page.findChild<QPushButton*>(QStringLiteral("resetLogicFilters"))->click();
        page.findChild<QPushButton*>(QStringLiteral("collapseAllLogicGroups"))->click();
        QVERIFY(table->isRowHidden(1)); QVERIFY(table->isRowHidden(2));
        QVERIFY(table->isRowHidden(4));
        page.findChild<QPushButton*>(QStringLiteral("expandAllLogicGroups"))->click();
        for (int row = 0; row < table->rowCount(); ++row) { QVERIFY(!table->isRowHidden(row)); }
        QSignalSpy enabled(&page, &LogicListPage::enabledChanged);
        auto* check = page.findChild<QCheckBox*>(QStringLiteral("logicBindingEnabled_b"));
        QVERIFY(check); check->click();
        QCOMPARE(enabled.size(), 1); QCOMPARE(enabled.first()[0].toString(), b.id);
        QCOMPARE(enabled.first()[1].toBool(), false);
    }

    void logicListReusesExistingWindowsAndPersistsFineTuning()
    {
        QTemporaryDir directory;
        AppConfig config;
        ReplicaConfig replica; replica.id = "existing";
        replica.sourceTitle = QStringLiteral("EVE - A"); replica.capturedRegion = QRect(0, 0, 2, 1);
        replica.position = QPoint(210, 220); replica.size = QSize(180, 90);
        config.replicas = {replica};
        config.regionPresets = {{QStringLiteral("护盾"), replica.capturedRegion}};
        const auto presetId = logicRegionPresetId(config.regionPresets.first());
        ColorRule rule; rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, presetId}};
        ColorRule other = rule; other.number = 2;
        config.colorRules = {rule, other};
        LogicBindingConfig binding; binding.id = "first"; binding.ruleNumber = 1;
        binding.sourceTitle = replica.sourceTitle;
        config.logicBindings = {binding};
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 123, L"EVE - A"); setMockWindow(1, 456, L"EVE - B"); mockWindowCount = 2;
        NativeGateway gateway(functions());
        QString secondId;
        {
            MainWindow manager(gateway, directory.path());
            auto* runtime = manager.findChild<LogicBindingRuntime*>();
            QCOMPARE(manager.replicaWindows().size(), 1);
            const auto first = runtime->windowsForBinding("first"); QCOMPARE(first.size(), 1);
            QCOMPARE(first.first()->size(), replica.size);
            first.first()->setCapturedRegion(QRect(0, 0, 1, 1));
            auto* page = manager.findChild<LogicListPage*>();
            emit page->addForSourcesRequested(2, {{123, "EVE - A"}});
            QCoreApplication::processEvents();
            QCOMPARE(manager.replicaWindows().size(), 1);
            manager.close();
        }
        AppConfig saved; QVERIFY2(store.load(saved, &error), qPrintable(error));
        QCOMPARE(saved.replicas.size(), 1);
        QCOMPARE(saved.logicBindings.size(), 2);
        for (const auto& item : saved.logicBindings) { QCOMPARE(item.windowIds.value(presetId), replica.id); }
        secondId = saved.logicBindings.last().id;
        {
            MainWindow manager(gateway, directory.path());
            auto* runtime = manager.findChild<LogicBindingRuntime*>();
            QCOMPARE(manager.replicaWindows().size(), 1);
            QCOMPARE(runtime->windowsForBinding("first"), runtime->windowsForBinding(secondId));
            QCOMPARE(runtime->windowsForBinding("first").first()->capturedRegion(),
                std::optional<QRect>(QRect(0, 0, 1, 1)));
            auto* page = manager.findChild<LogicListPage*>();
            auto* table = page->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
            auto* source = qobject_cast<QComboBox*>(table->cellWidget(logicDataRow(table, 1), 2)); QVERIFY(source);
            source->setCurrentIndex(2); emit source->activated(2);
            QCoreApplication::processEvents();
            QCOMPARE(manager.replicaWindows().size(), 2);
            QCOMPARE(runtime->windowsForBinding("first").first()->source()->hwnd, std::uintptr_t{123});
            QCOMPARE(runtime->windowsForBinding(secondId).first()->source()->hwnd, std::uintptr_t{456});
            manager.close();
        }
        mockWindowCount = 0;
    }

    void cachedLogicWindowsSurviveSourceRestartWithoutDuplicates_data()
    {
        QTest::addColumn<bool>("restoreWithGame");
        QTest::newRow("restore-on-startup") << false;
        QTest::newRow("restore-with-game") << true;
    }

    void cachedLogicWindowsSurviveSourceRestartWithoutDuplicates()
    {
        QFETCH(bool, restoreWithGame);
        QTemporaryDir directory;
        AppConfig config;
        config.restoreWindowsWithGame = restoreWithGame;
        config.regionPresets = {{QStringLiteral("护盾"), QRect(0, 0, 2, 1)}};
        const auto presetId = logicRegionPresetId(config.regionPresets.first());
        config.regionPresets.first().displayMargins = QMargins(0, 0, 3, 3);
        ColorRule rule; rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, presetId}};
        config.colorRules = {rule};
        ReplicaConfig replica; replica.id = "saved-window";
        replica.sourceTitle = QStringLiteral("EVE - A");
        replica.capturedRegion = QRect(0, 0, 1, 1); // A saved fine-tuned region.
        replica.position = QPoint(210, 220); replica.size = QSize(180, 180);
        config.replicas = {replica};
        LogicBindingConfig binding; binding.id = "saved-binding"; binding.ruleNumber = 1;
        binding.sourceTitle = replica.sourceTitle;
        binding.windowIds.insert(presetId, replica.id);
        config.logicBindings = {binding};
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        NativeGateway gateway(functions());
        for (const auto hwnd : {456, 789, 123}) {
            setMockWindow(0, hwnd, L"EVE - A"); mockWindowCount = 1;
            MainWindow manager(gateway, directory.path());
            auto* page = manager.findChild<LogicListPage*>(); QVERIFY(page);
            for (int refresh = 0; refresh < 3; ++refresh) {
                emit page->refreshRequested();
                QCoreApplication::processEvents();
                QCOMPARE(manager.replicaWindows().size(), 1);
            }
            auto* window = manager.replicaWindows().first();
            QVERIFY(window->source());
            QCOMPARE(window->source()->hwnd, std::uintptr_t(hwnd));
            QCOMPARE(window->capturedRegion(), std::optional<QRect>(replica.capturedRegion));
            QCOMPARE(window->displaySourceRegion(), QRect(0, 0, 4, 4));
            QCOMPARE(window->size(), replica.size);
            QCOMPARE(window->pos(), replica.position);
            manager.close();
            AppConfig saved; QVERIFY2(store.load(saved, &error), qPrintable(error));
            QCOMPARE(saved.replicas.size(), 1);
            QCOMPARE(saved.replicas.first().id, replica.id);
            QCOMPARE(saved.logicBindings.first().windowIds.value(presetId), replica.id);
            QCOMPARE(saved.logicBindings.first().sourceProcessName, QStringLiteral("exefile.exe"));
        }
        mockWindowCount = 0;
    }

    void exitingAccountClosesAllItsLogicWindows_data()
    {
        QTest::addColumn<bool>("restoreWithGame");
        QTest::newRow("restore-disabled") << false;
        QTest::newRow("restore-enabled") << true;
    }

    void exitingAccountClosesAllItsLogicWindows()
    {
        QFETCH(bool, restoreWithGame);
        QTemporaryDir directory;
        AppConfig config;
        config.restoreWindowsWithGame = restoreWithGame;
        config.regionPresets = {{QStringLiteral("护盾"), QRect(0, 0, 2, 1)},
            {QStringLiteral("速度"), QRect(2, 0, 2, 1)}};
        ColorRule rule; rule.number = 1;
        rule.windowConditions = {
            {QStringLiteral("红色"), QStringLiteral(">=2"), -1, logicRegionPresetId(config.regionPresets.first())},
            {QStringLiteral("红色"), QStringLiteral(">=2"), -1, logicRegionPresetId(config.regionPresets[1])}};
        config.colorRules = {rule};
        LogicBindingConfig binding; binding.id = "exiting-account"; binding.ruleNumber = 1;
        binding.sourceTitle = QStringLiteral("EVE - A");
        config.logicBindings = {binding};
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 123, L"EVE - A");
        setMockWindow(1, 456, L"EVE - B");
        mockWindowCount = 2;
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        QTRY_COMPARE(manager.replicaWindows().size(), 2);
        auto* other = manager.createReplica();
        other->selectSource({456, QStringLiteral("EVE - B")});
        // Remove A while successful DWM calls and the cached catalog still
        // describe its old surfaces. B must remain active.
        setMockWindow(0, 456, L"EVE - B");
        mockWindowCount = 1;
        QTRY_COMPARE_WITH_TIMEOUT(manager.replicaWindows().size(), 1, 6000);
        QCOMPARE(manager.replicaWindows().first(), other);
        QVERIFY(other->source());
        QCOMPARE(other->source()->hwnd, std::uintptr_t{456});
        emit manager.findChild<LogicListPage*>()->refreshRequested();
        QCoreApplication::processEvents();
        QCOMPARE(manager.replicaWindows().size(), 1);
        if (restoreWithGame) {
            setMockWindow(1, 789, L"EVE - A");
            mockWindowCount = 2;
            emit manager.findChild<LogicListPage*>()->refreshRequested();
            QTRY_COMPARE_WITH_TIMEOUT(manager.replicaWindows().size(), 3, 6000);
            for (auto* window : manager.replicaWindows()) {
                QVERIFY(window->source());
                if (window != other) { QCOMPARE(window->source()->hwnd, std::uintptr_t{789}); }
            }
        }
        manager.close();
        mockWindowCount = 0;
    }

    void logicShortcutSelectsOnlyTheForegroundAccountsMatchingChain()
    {
        QTemporaryDir directory;
        AppConfig config;
        config.regionPresets = {{QStringLiteral("local"), QRect(0, 0, 2, 1), 3000}};
        const auto region = logicRegionPresetId(config.regionPresets.first());
        ColorRule warning; warning.number = 41;
        warning.windowConditions = {{QStringLiteral("红色"), ">=2", -1, region}};
        warning.windowSwitches = {{region, QColor(Qt::green), 72}};
        warning.triggerFeedback = TriggerFeedback::Popup;
        ColorRule reverse = warning; reverse.number = 72;
        reverse.windowConditions.first().pixel = QStringLiteral("蓝色");
        reverse.windowSwitches = {{region, QColor(Qt::blue), 41}};
        ColorRule independent = warning; independent.number = 99;
        independent.windowSwitches.clear();
        independent.windowConditions.first().expression = QStringLiteral(">=5");
        config.colorRules = {warning, reverse, independent};
        LogicBindingConfig a; a.ruleNumber = 41; a.sourceTitle = "EVE - A";
        LogicBindingConfig b; b.ruleNumber = 41; b.sourceTitle = "EVE - B";
        LogicBindingConfig other; other.ruleNumber = 99; other.sourceTitle = a.sourceTitle;
        config.logicBindings = {a, b, other};
        QVERIFY(JsonConfigStore(directory.path()).save(config));
        setMockWindow(0, 123, L"EVE - A");
        setMockWindow(1, 456, L"EVE - B");
        mockWindowCount = 2;
        const auto reset = qScopeGuard([] { mockWindowCount = 0; });
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* runtime = &manager.services_.colorRuntime;
        const auto active = [&](quintptr hwnd) {
            QSet<int> definitions;
            for (const auto& rule : std::as_const(runtime->rules_)) {
                if (runtime->sourceForReplica(rule.targetReplicaId) == hwnd
                    && runtime->engine_.ruleActive(rule.number)) {
                    definitions.insert(rule.definitionNumber);
                }
            }
            return definitions;
        };
        QCOMPARE(active(123), (QSet<int>{41, 99}));
        QCOMPARE(active(456), QSet<int>{41});
        auto* bindingRuntime = manager.findChild<LogicBindingRuntime*>();
        QVERIFY(bindingRuntime);
        const auto windows = bindingRuntime->windowsForBinding(a.id);
        QCOMPARE(windows.size(), 1);
        // A popup only waits for acknowledgement when it reveals a hidden window.
        windows.first()->hide();
        emit windows.first()->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(runtime->pending_.size(), 1);
        // A's trigger must not authorize the same shortcut for B or another rule.
        emit manager.services_.shortcuts.logicShortcutPressed(41, 72, 456, true);
        emit manager.services_.shortcuts.logicShortcutPressed(99, 0, 123, true);
        QCOMPARE(active(456), QSet<int>{41});
        emit manager.services_.shortcuts.logicShortcutPressed(41, 72, 999);
        emit manager.services_.shortcuts.logicShortcutPressed(41, 404, 123);
        emit manager.services_.shortcuts.logicShortcutPressed(72, 99, 123);
        QCOMPARE(active(123), (QSet<int>{41, 99}));
        QCOMPARE(runtime->pending_.size(), 1);
        emit manager.services_.shortcuts.logicShortcutPressed(41, 72, 123, true);
        QVERIFY(runtime->pending_.isEmpty());
        QVERIFY(!windows.first()->isFlashActive());
        QCOMPARE(windows.first()->borderColor(), QColor(Qt::blue));
        emit manager.services_.shortcuts.logicShortcutPressed(41, 72, 123);
        QCOMPARE(active(123), (QSet<int>{72, 99}));
        QCOMPARE(active(456), QSet<int>{41});
        emit manager.services_.shortcuts.logicShortcutPressed(kLegacyAnyLogicRule, 72, 456);
        emit manager.services_.shortcuts.logicShortcutPressed(72, 41, 123);
        QCOMPARE(active(123), (QSet<int>{41, 99}));
        QCOMPARE(active(456), QSet<int>{72});
        manager.services_.config.logicBindings[0].enabled = false;
        manager.services_.colorLogic.refreshBindings(true);
        emit manager.services_.shortcuts.logicShortcutPressed(41, 72, 123);
        QCOMPARE(active(123), QSet<int>{99});
        QCOMPARE(active(456), QSet<int>{72});
        // End the actual running rule after a jump, even though the entry is #41.
        emit manager.services_.shortcuts.logicShortcutPressed(41, 0, 456);
        QCOMPARE(active(456), QSet<int>{72});
        emit manager.services_.shortcuts.logicShortcutPressed(72, 0, 456);
        QVERIFY(active(456).isEmpty());
        QVERIFY(!manager.services_.config.logicBindings[1].enabled);
        emit manager.services_.shortcuts.logicShortcutPressed(0, 41, 456);
        QCOMPARE(active(456), QSet<int>{41});
        QCOMPARE(manager.services_.config.logicBindings.size(), 3);
        QCOMPARE(active(123), QSet<int>{99});
    }

    void logicShortcutStartsStopsAndSwitchesIndependentBindings()
    {
        QTemporaryDir directory;
        AppConfig config;
        config.regionPresets = {{QStringLiteral("local"), QRect(0, 0, 2, 1), 3000}};
        ColorRule first; first.number = 10;
        first.windowConditions = {{QStringLiteral("红色"), ">=2", -1, logicRegionPresetId(config.regionPresets.first())}};
        ColorRule second = first; second.number = 20;
        ColorRule broken = first; broken.number = 30;
        broken.windowConditions.first().replicaId = "deleted";
        config.colorRules = {first, second, broken};
        JsonConfigStore store(directory.path());
        QVERIFY(store.save(config));
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        const auto reset = qScopeGuard([] { mockWindowCount = 0; });
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        const auto press = [&](int from, int to) {
            emit manager.services_.shortcuts.logicShortcutPressed(from, to, 123);
        };
        const auto& bindings = manager.services_.config.logicBindings;
        press(10, 20); // A missing source must not create or start the target.
        press(0, 0);
        QVERIFY(bindings.isEmpty());
        manager.services_.colorLogic.setAccountEnabled("EVE - A", false);
        press(0, 10);
        QVERIFY(bindings.isEmpty());
        manager.services_.colorLogic.setAccountEnabled("EVE - A", true);
        press(0, 10);
        press(0, 10);
        QCOMPARE(bindings.size(), 1);
        QCOMPARE(bindings.first().ruleNumber, 10);
        QVERIFY(bindings.first().enabled);
        press(10, 30); // An unusable target must not turn off the working rule.
        QCOMPARE(bindings.size(), 1);
        QVERIFY(bindings.first().enabled);
        press(10, 20);
        QCOMPARE(bindings.size(), 2);
        QVERIFY(!bindings.first().enabled);
        QVERIFY(bindings.last().enabled);
        QCOMPARE(bindings.last().ruleNumber, 20);
        QCOMPARE(manager.replicaWindows().size(), 1);
        press(0, 10);
        QVERIFY(bindings.first().enabled && bindings.last().enabled);
        press(20, 0);
        press(20, 0);
        QVERIFY(bindings.first().enabled && !bindings.last().enabled);
        manager.persistConfiguration();
        AppConfig saved;
        QVERIFY(store.load(saved));
        QCOMPARE(saved.logicBindings, bindings);
    }

    void failedShortcutRestoresWorkspaceAndCanRetry_data()
    {
        QTest::addColumn<bool>("switching");
        QTest::newRow("start") << false;
        QTest::newRow("switch-with-shared-window") << true;
    }

    void failedShortcutRestoresWorkspaceAndCanRetry()
    {
        QFETCH(bool, switching);
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        auto config = singleSamplingBindingConfig();
        config.regionPresets.append({"extra", QRect(4, 0, 2, 1), 3000});
        auto target = config.colorRules.first();
        target.number = 2;
        target.windowConditions.append({QStringLiteral("白色"), ">=1", -1,
            logicRegionPresetId(config.regionPresets.last())});
        config.colorRules.append(target);
        if (!switching) { config.logicBindings.clear(); }
        QVERIFY(store.save(config));
        const auto reset = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockWindowCount = count;
            mockWindows[0] = source;
            mockRejectedSource = 0;
        });
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        auto api = functions();
        api.createThumbnail = [](std::uintptr_t destination, std::uintptr_t source,
                                 std::uintptr_t* handle) -> std::int32_t {
            return source == mockRejectedSource ? -9 : ::create(destination, source, handle);
        };
        NativeGateway gateway(api);
        MainWindow manager(gateway, directory.path());
        auto* runtime = manager.findChild<LogicBindingRuntime*>();
        QVERIFY(runtime);
        const auto before = manager.replicaWindows();
        QCOMPARE(before.size(), switching ? 1 : 0);
        const auto previous = manager.services_.config.logicBindings;
        const auto savedReplicas = manager.services_.config.replicas;
        const auto workspace = manager.services_.replicas.snapshot();
        const auto press = [&] {
            emit manager.services_.shortcuts.logicShortcutPressed(switching ? 1 : 0, 2, 123);
        };
        mockRejectedSource = 123;
        press();
        QCOMPARE(manager.replicaWindows(), before);
        QCOMPARE(manager.replicaRows().size(), before.size());
        QCOMPARE(manager.services_.config.logicBindings, previous);
        QCOMPARE(manager.services_.config.replicas, savedReplicas);
        QCOMPARE(manager.services_.replicas.snapshot(), workspace);
        if (switching) {
            QCOMPARE(runtime->windowsForBinding(previous.first().id), before);
            QCOMPARE(before.first()->source()->hwnd, quintptr(123));
        }
        manager.persistConfiguration();
        AppConfig saved;
        QVERIFY(store.load(saved));
        QCOMPARE(saved.replicas, workspace);
        QCOMPARE(saved.logicBindings, previous);

        mockRejectedSource = 0;
        press();
        QCoreApplication::processEvents(); // Queued close notifications must not retire the retry.
        QCOMPARE(manager.replicaWindows().size(), 2);
        QCOMPARE(manager.services_.config.logicBindings.size(), previous.size() + 1);
        QVERIFY(manager.services_.config.logicBindings.last().enabled);
        if (switching) { QVERIFY(!manager.services_.config.logicBindings.first().enabled); }
    }

    void failedShortcutRestoresReusedAndDormantReplicas()
    {
        QTemporaryDir directory;
        auto config = singleSamplingBindingConfig();
        config.regionPresets.append({"second", QRect(4, 0, 2, 1)});
        config.colorRules.first().windowConditions.append({QStringLiteral("白色"), ">=1", -1,
            logicRegionPresetId(config.regionPresets.last())});
        config.logicBindings.first().enabled = false;
        ReplicaConfig original;
        original.capturedRegion = config.regionPresets.first().region;
        config.replicas = {original};
        JsonConfigStore store(directory.path());
        QVERIFY(store.save(config));

        static std::uintptr_t acceptedDestination;
        const auto reset = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockWindowCount = count;
            mockWindows[0] = source;
            acceptedDestination = 0;
        });
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        auto api = functions();
        api.createThumbnail = [](std::uintptr_t destination, std::uintptr_t source,
                                 std::uintptr_t* handle) -> std::int32_t {
            return destination == acceptedDestination ? ::create(destination, source, handle) : -9;
        };
        NativeGateway gateway(api);
        MainWindow manager(gateway, directory.path());
        QCOMPARE(manager.replicaWindows().size(), 1);
        auto* window = manager.replicaWindows().first();
        acceptedDestination = static_cast<std::uintptr_t>(window->winId());
        QVERIFY(!window->source());
        const auto geometry = window->geometry();
        const auto minimum = window->minimumSize();
        const auto aspect = window->contentAspectRatio();
        const auto colors = window->statisticsColors();
        const auto message = window->emptyLabel()->text();
        ReplicaConfig dormant;
        dormant.sourceTitle = QStringLiteral("EVE - A");
        dormant.capturedRegion = config.regionPresets.last().region;
        manager.services_.replicas.appendDormant(dormant);
        const auto before = manager.services_.replicas.snapshot();
        QSignalSpy selected(window, &ReplicaWindow::sourceTitleChanged);
        emit manager.services_.shortcuts.logicShortcutPressed(0, 1, 123);
        QVERIFY(!selected.isEmpty()); // The first window was reused before the second failed.
        QCOMPARE(manager.replicaWindows(), QList<ReplicaWindow*>{window});
        QVERIFY(!window->source());
        QCOMPARE(window->emptyLabel()->text(), message);
        QCOMPARE(window->contentAspectRatio(), aspect);
        QCOMPARE(window->minimumSize(), minimum);
        QCOMPARE(window->geometry(), geometry);
        QCOMPARE(window->statisticsColors(), colors);
        QVERIFY(manager.replicaRows().first()->sourceCombo()->isEnabled());
        QCOMPARE(manager.services_.replicas.dormantConfigs(), QList<ReplicaConfig>{dormant});
        QCOMPARE(manager.services_.replicas.snapshot(), before);
        QCOMPARE(manager.services_.config.logicBindings, config.logicBindings);
    }

    void disappearingShortcutSourceDoesNotCloseAnExistingWindow()
    {
        QTemporaryDir directory;
        auto config = singleSamplingBindingConfig();
        const auto proposed = config.logicBindings;
        config.logicBindings.clear();
        ReplicaConfig original;
        original.capturedRegion = config.regionPresets.first().region;
        config.replicas = {original};
        QVERIFY(JsonConfigStore(directory.path()).save(config));
        const auto reset = qScopeGuard([count = mockWindowCount] { mockWindowCount = count; });
        mockWindowCount = 0;
        auto api = functions();
        api.createThumbnail = [](std::uintptr_t, std::uintptr_t, std::uintptr_t*) -> std::int32_t {
            return -9;
        };
        NativeGateway gateway(api);
        MainWindow manager(gateway, directory.path());
        QCOMPARE(manager.replicaWindows().size(), 1);
        auto* window = manager.replicaWindows().first();
        const auto before = manager.services_.replicas.snapshot();
        // The shortcut saw this source, but it vanished before thumbnail creation.
        const WindowSnapshot snapshot{{WindowInfo{123, QStringLiteral("EVE - A")}}, true};
        QVERIFY(!manager.services_.restore.tryBindings(snapshot, proposed, [] { return false; }));
        QCoreApplication::processEvents();
        QCOMPARE(manager.replicaWindows(), QList<ReplicaWindow*>{window});
        QVERIFY(!window->isClosing());
        QVERIFY(!window->source());
        QCOMPARE(manager.services_.replicas.snapshot(), before);
        QVERIFY(manager.services_.config.logicBindings.isEmpty());
    }

    void logicShortcutRequiresCurrentTriggerBeforeCreatingTargetOrStopping()
    {
        QTemporaryDir directory;
        AppConfig config;
        config.regionPresets = {{QStringLiteral("local"), QRect(0, 0, 2, 1), 3000}};
        ColorRule first; first.number = 10;
        first.windowConditions = {{QStringLiteral("红色"), ">=2", -1, logicRegionPresetId(config.regionPresets.first())}};
        first.postTriggerAction = PostTriggerAction::ReverseWait;
        ColorRule second = first; second.number = 20;
        second.windowConditions.first().pixel = QStringLiteral("白色");
        config.colorRules = {first, second};
        LogicBindingConfig binding; binding.ruleNumber = 10; binding.sourceTitle = "EVE - A";
        config.logicBindings = {binding};
        QVERIFY(JsonConfigStore(directory.path()).save(config));
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        const auto reset = qScopeGuard([] { mockWindowCount = 0; });
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        const auto press = [&](int from, int to) {
            emit manager.services_.shortcuts.logicShortcutPressed(from, to, 123, true);
        };
        const auto& bindings = manager.services_.config.logicBindings;
        auto* bindingRuntime = manager.findChild<LogicBindingRuntime*>();
        QVERIFY(bindingRuntime);
        const auto windows = bindingRuntime->windowsForBinding(binding.id);
        QCOMPARE(windows.size(), 1);
        auto* window = windows.first();
        press(10, 20);
        QCOMPARE(bindings.size(), 1);
        QVERIFY(bindings.first().enabled);
        emit window->colorStatisticsChanged({10, 2, 0});
        emit window->colorStatisticsChanged({10, 0, 0});
        press(10, 20);
        QCOMPARE(bindings.size(), 1);
        QVERIFY(bindings.first().enabled);

        // Adding the white target changes the shared window's sampled colors.
        emit window->colorStatisticsChanged({10, 2, 0});
        press(10, 20);
        QCOMPARE(bindings.size(), 2);
        QVERIFY(!bindings.first().enabled && bindings.last().enabled);
        press(20, 0);
        QVERIFY(bindings.last().enabled);
        emit window->colorStatisticsChanged({10, 0, 2});
        press(20, 0);
        QVERIFY(!bindings.last().enabled);
    }

    void samplingResumesWhenThumbnailRecoversOnTheSameReplica()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto config = singleSamplingBindingConfig();
        const auto& binding = config.logicBindings.first();
        QString error;
        QVERIFY2(JsonConfigStore(directory.path()).save(config, &error), qPrintable(error));

        const auto reset = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockWindowCount = count;
            mockWindows[0] = source;
            mockRejectedSource = 0;
            mockCaptureWidth = mockCaptureHeight = 0;
            mockCaptureColors.clear();
        });
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        mockRejectedSource = 123;
        mockCaptureWidth = 2;
        mockCaptureHeight = 1;
        mockCaptureColors.assign(2, qRgb(255, 0, 0));
        auto api = functions();
        api.createThumbnail = [](std::uintptr_t destination, std::uintptr_t source,
                                 std::uintptr_t* handle) -> std::int32_t {
            if (source == mockRejectedSource) { return -9; }
            return ::create(destination, source, handle);
        };
        NativeGateway gateway(api);
        MainWindow manager(gateway, directory.path());
        auto* runtime = manager.findChild<LogicBindingRuntime*>();
        QVERIFY(runtime);
        QCOMPARE(manager.replicaWindows().size(), 1);
        auto* window = manager.replicaWindows().first();
        QVERIFY(!window->source());
        QCOMPARE(runtime->statuses().value(binding.id), QStringLiteral("关联小窗尚未就绪"));
        QSignalSpy samples(window, &ReplicaWindow::colorStatisticsChanged);

        // Simulate the regular catalog notification, without forcing a logic refresh.
        mockRejectedSource = 0;
        emit gateway.windowCatalog().refreshed(gateway.windowCatalog().snapshot());
        QVERIFY(window->source());
        QCOMPARE(runtime->windowsForBinding(binding.id), QList<ReplicaWindow*>{window});
        QTRY_VERIFY(!samples.isEmpty());
        const auto sample = samples.first().first().value<PixelStatistics>();
        QCOMPARE(sample.pixelCount, qsizetype{2});
        QCOMPARE(sample.redCount, 2);
    }

    void startupBindingRecoversFromTheDeliveredSnapshot()
    {
        QTemporaryDir directory;
        const auto config = singleSamplingBindingConfig();
        const auto id = config.logicBindings.first().id;
        QVERIFY(JsonConfigStore(directory.path()).save(config));
        const auto reset = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockEnumerationFails = false;
            mockWindowCount = count;
            mockWindows[0] = source;
        });
        mockEnumerationFails = true;
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* runtime = manager.findChild<LogicBindingRuntime*>();
        auto* timer = manager.findChild<StatisticsCoordinator*>()->findChild<QTimer*>();
        QVERIFY(runtime && timer);
        QCOMPARE(manager.services_.config.logicBindings, config.logicBindings);
        QVERIFY(manager.replicaWindows().isEmpty());
        QVERIFY(!timer->isActive());

        auto& catalog = gateway.windowCatalog();
        mockEnumerationFails = false;
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        const auto delivered = catalog.snapshot(true);
        QVERIFY(delivered.available);
        // Make both the current cache and a fresh enumeration disagree with the notification.
        mockWindowCount = 0;
        QVERIFY(catalog.snapshot(true).available);
        mockEnumerationFails = true;
        QVERIFY(!catalog.snapshot(true).available);
        const int before = mockEnumerationCount;
        emit catalog.refreshed(delivered);
        QCOMPARE(mockEnumerationCount, before);
        const auto active = runtime->windowsForBinding(id);
        QCOMPARE(active.size(), 1);
        QVERIFY(active.first()->source());
        QCOMPARE(active.first()->source()->hwnd, std::uintptr_t{123});
        QVERIFY(timer->isActive());

        // A recovered association must reach disk without another edit or shutdown.
        AppConfig saved;
        JsonConfigStore store(directory.path());
        QTRY_VERIFY(store.load(saved) && saved.replicas.size() == 1);
        QCOMPARE(saved.logicBindings, manager.services_.config.logicBindings);
        QCOMPARE(saved.logicBindings.first().windowIds.size(), 1);
    }

    void bindingSurvivesFailedEnumerationButHonorsEdits_data()
    {
        QTest::addColumn<bool>("remove");
        QTest::newRow("disable") << false;
        QTest::newRow("remove") << true;
    }

    void bindingSurvivesFailedEnumerationButHonorsEdits()
    {
        QFETCH(bool, remove);
        QTemporaryDir directory;
        auto config = singleSamplingBindingConfig();
        config.restoreWindowsWithGame = !remove;
        const auto id = config.logicBindings.first().id;
        QVERIFY(JsonConfigStore(directory.path()).save(config));

        const auto reset = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockEnumerationFails = false;
            mockWindowCount = count;
            mockWindows[0] = source;
        });
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* page = manager.findChild<LogicListPage*>();
        auto* runtime = manager.findChild<LogicBindingRuntime*>();
        auto* timer = manager.findChild<StatisticsCoordinator*>()->findChild<QTimer*>();
        QVERIFY(page && runtime && timer);
        const auto original = runtime->windowsForBinding(id);
        QCOMPARE(original.size(), 1);
        const auto boundStatus = runtime->statuses().value(id);
        QVERIFY(timer->isActive());
        QSignalSpy invalidated(original.first(), &ReplicaWindow::pixelStatisticsUnavailable);
        QSignalSpy failures(&gateway.windowCatalog(), &WindowCatalog::refreshFailed);

        // A failed enumeration and a successful empty one both return zero native rows.
        mockWindowCount = 0;
        mockEnumerationFails = true;
        emit page->refreshRequested();
        QVERIFY(!failures.isEmpty());
        QCOMPARE(runtime->windowsForBinding(id), original);
        QCOMPARE(runtime->statuses().value(id), boundStatus);
        auto* table = page->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
        QVERIFY(table);
        auto* source = qobject_cast<QComboBox*>(table->cellWidget(logicDataRow(table, 0), 2));
        QVERIFY(source);
        QCOMPARE(source->currentData().value<WindowInfo>().hwnd, std::uintptr_t{123});
        QVERIFY(timer->isActive());
        QVERIFY(invalidated.isEmpty());

        mockEnumerationFails = false;
        emit page->refreshRequested();
        QVERIFY(runtime->windowsForBinding(id).isEmpty());
        QCOMPARE(runtime->statuses().value(id), QStringLiteral("源窗口失联或标题不唯一"));
        QVERIFY(!timer->isActive());

        setMockWindow(0, 456, L"EVE - A");
        mockWindowCount = 1;
        emit page->refreshRequested();
        const auto recovered = runtime->windowsForBinding(id);
        QCOMPARE(recovered.size(), 1);
        QVERIFY(recovered.first()->source());
        QCOMPARE(recovered.first()->source()->hwnd, std::uintptr_t{456});
        QVERIFY(timer->isActive());

        mockEnumerationFails = true;
        emit page->refreshRequested();
        QVERIFY(timer->isActive());
        auto* selector = manager.replicaRows().first()->sourceCombo();
        QVERIFY(!selector->isEnabled());
        if (remove) {
            emit page->removeRequested(id);
            QVERIFY(!runtime->statuses().contains(id));
        } else {
            emit page->enabledChanged(id, false);
            QCOMPARE(runtime->statuses().value(id), QStringLiteral("已停用"));
        }
        QVERIFY(selector->isEnabled());
        QVERIFY(runtime->windowsForBinding(id).isEmpty());
        QVERIFY(!timer->isActive());
    }

    void samplingAndBindingsOutliveColorPages()
    {
        QTemporaryDir directory;
        const auto config = singleSamplingBindingConfig();
        const auto id = config.logicBindings.first().id;
        QVERIFY(JsonConfigStore(directory.path()).save(config));
        const auto reset = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockWindowCount = count;
            mockWindows[0] = source;
        });
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* runtime = manager.findChild<LogicBindingRuntime*>();
        auto* timer = manager.findChild<StatisticsCoordinator*>()->findChild<QTimer*>();
        auto* rules = manager.findChild<ColorRulePage*>();
        auto* bindings = manager.findChild<LogicListPage*>();
        QVERIFY(runtime && timer && rules && bindings);
        QVERIFY(timer->isActive());
        delete rules;
        delete bindings;

        manager.services_.config.logicBindings.first().enabled = false;
        manager.services_.colorLogic.refreshWindows();
        QVERIFY(runtime->windowsForBinding(id).isEmpty());
        QVERIFY(!timer->isActive());
        manager.services_.config.colorRules.first().note = QStringLiteral("更新后的规则");
        manager.services_.config.logicBindings.first().enabled = true;
        setMockWindow(0, 456, L"EVE - A");
        manager.services_.colorLogic.refreshBindings(true);
        const auto active = runtime->windowsForBinding(id);
        QCOMPARE(active.size(), 1);
        QVERIFY(active.first()->source());
        QCOMPARE(active.first()->source()->hwnd, std::uintptr_t{456});
        QVERIFY(timer->isActive());

        // Each page must display the current state as soon as it is constructed.
        std::unique_ptr<QWidget> list(manager.services_.colorLogic.buildLogicListPage());
        auto* table = list->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
        QVERIFY(table);
        const int row = logicDataRow(table, 0);
        QVERIFY(row >= 0);
        QCOMPARE(table->item(row, 3)->text(), runtime->statuses().value(id));
        auto* source = qobject_cast<QComboBox*>(table->cellWidget(row, 2));
        QVERIFY(source);
        QCOMPARE(source->currentData().value<WindowInfo>().hwnd, std::uintptr_t{456});
        std::unique_ptr<QWidget> editor(manager.services_.colorLogic.buildRulePage(&manager));
        auto* definitions = editor->findChild<QTableWidget*>(QStringLiteral("colorRuleTable"));
        QVERIFY(definitions);
        QCOMPARE(definitions->rowCount(), 1);
        QCOMPARE(definitions->item(0, 1)->text(), QStringLiteral("更新后的规则"));
        QVERIFY(definitions->item(0, 2)->text().contains(QStringLiteral("shared")));
    }

    void samplingStopsWhenLastBindingIsDisabledOrRemoved()
    {
        QTemporaryDir directory;
        AppConfig config;
        config.regionPresets = {{QStringLiteral("shared"), QRect(0, 0, 2, 1), 3000}};
        const auto region = logicRegionPresetId(config.regionPresets.first());
        ColorRule first; first.number = 1;
        first.windowConditions = {{QStringLiteral("红色"), ">=2", -1, region}};
        ColorRule second = first; second.number = 2;
        config.colorRules = {first, second};
        LogicBindingConfig a; a.ruleNumber = 1; a.sourceTitle = "EVE - A";
        LogicBindingConfig b; b.ruleNumber = 2; b.sourceTitle = a.sourceTitle;
        config.logicBindings = {a, b};
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 123, L"EVE - A"); mockWindowCount = 1;
        const auto reset = qScopeGuard([] { mockWindowCount = 0; });
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* page = manager.findChild<LogicListPage*>();
        auto* runtime = manager.findChild<LogicBindingRuntime*>();
        auto* scheduler = manager.findChild<StatisticsCoordinator*>();
        auto* timer = scheduler->findChild<QTimer*>();
        auto* table = page->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
        const auto shared = runtime->windowsForBinding(a.id);
        QCOMPARE(shared.size(), 1);
        QCOMPARE(runtime->windowsForBinding(b.id), shared);
        auto* sample = shared.first();
        auto* status = manager.replicaRows().first()->findChild<QLabel*>(QStringLiteral("statisticsStatus"));
        QVERIFY(status);
        QCOMPARE(status->text(), QStringLiteral("统计中"));
        auto* homeStatus = manager.findChild<QLabel*>(QStringLiteral("statisticsCaptureStatus"));
        QVERIFY(homeStatus);
        QVERIFY(!homeStatus->text().contains(QStringLiteral("没有采样任务")));
        auto* unbound = manager.createReplica();
        unbound->selectSource({123, a.sourceTitle});
        unbound->setStatisticsInterval(1500);
        auto* unboundStatus = manager.replicaRows().last()->findChild<QLabel*>(QStringLiteral("statisticsStatus"));
        QVERIFY(unboundStatus);
        QCOMPARE(unboundStatus->text(), QStringLiteral("未统计"));
        manager.findChild<QPushButton*>(QStringLiteral("collapseAllReplicas"))->click();
        auto* collapsed = manager.replicaRows().first()->findChild<QLabel*>(QStringLiteral("collapsedStatisticsStatus"));
        QVERIFY(collapsed && !collapsed->isHidden());
        QCOMPARE(collapsed->text(), QStringLiteral("统计中 1/2"));
        QVERIFY(collapsed->toolTip().contains(QStringLiteral("未统计")));
        auto* estimate = manager.replicaRows().first()->findChild<QLabel*>(QStringLiteral("replicaPerformanceEstimate"));
        QVERIFY(estimate);
        auto* filter = manager.findChild<QComboBox*>(QStringLiteral("replicaRegionFilter"));
        QVERIFY(filter);
        const int selected = filter->findData(manager.replicaRows().first()->currentRegionFilterName());
        QVERIFY(selected > 0);
        filter->setCurrentIndex(selected);
        QCOMPARE(collapsed->text(), QStringLiteral("统计中"));
        filter->setCurrentIndex(0);
        QCOMPARE(collapsed->text(), QStringLiteral("统计中 1/2"));
        sample->setStatisticsInterval(0);
        QCOMPARE(collapsed->text(), QStringLiteral("未统计"));
        QVERIFY(estimate->text().contains(QStringLiteral("统计未运行")));
        QCOMPARE(status->text(), QStringLiteral("未统计"));
        sample->setStatisticsInterval(3000);
        QCOMPARE(collapsed->text(), QStringLiteral("统计中 1/2"));
        QVERIFY(!estimate->text().contains(QStringLiteral("统计未运行")));
        QCOMPARE(status->text(), QStringLiteral("统计中"));
        QSignalSpy cleared(sample, &ReplicaWindow::pixelStatisticsUnavailable);
        QVERIFY(timer->isActive());
        auto toggle = [table](int index) {
            qobject_cast<QCheckBox*>(table->cellWidget(logicDataRow(table, index), 0))->click();
        };
        toggle(0);
        QVERIFY(timer->isActive());
        QCOMPARE(status->text(), QStringLiteral("统计中"));
        QCOMPARE(cleared.size(), 0);
        toggle(1);
        QVERIFY(!timer->isActive());
        QCOMPARE(collapsed->text(), QStringLiteral("未统计"));
        QCOMPARE(status->text(), QStringLiteral("未统计"));
        QCOMPARE(cleared.size(), 1);
        QCOMPARE(sample->statisticsIntervalMs(), 3000);
        unbound->setCapturedRegion(QRect(0, 0, 1, 1));
        sample->setStatisticsInterval(1500);
        QVERIFY(!timer->isActive());
        toggle(1);
        QVERIFY(timer->isActive());
        QCOMPARE(status->text(), QStringLiteral("统计中"));
        auto* pet = manager.findChild<DesktopPetPage*>();
        emit pet->accountLogicEnabledChanged(a.sourceTitle, false);
        QVERIFY(!timer->isActive());
        QCOMPARE(status->text(), QStringLiteral("未统计"));
        QVERIFY(homeStatus->text().contains(QStringLiteral("没有采样任务")));
        emit pet->accountLogicEnabledChanged(a.sourceTitle, true);
        QVERIFY(timer->isActive());
        QCOMPARE(status->text(), QStringLiteral("统计中"));
        QVERIFY(!homeStatus->text().contains(QStringLiteral("没有采样任务")));
        emit page->removeRequested(b.id);
        QVERIFY(!timer->isActive());
        QCOMPARE(status->text(), QStringLiteral("未统计"));
        manager.close();
    }

    void collapsedPerformanceEstimateUsesSourceScheduleAndCapturedSize()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QRect firstRegion(0, 0, 2, 1);
        AppConfig config;
        config.regionPresets = {{QStringLiteral("小区域"), firstRegion, 4000}};
        QString error;
        QVERIFY2(JsonConfigStore(directory.path()).save(config, &error), qPrintable(error));
        const auto restoreSources = qScopeGuard([count = mockWindowCount,
                                                a = mockWindows[0], b = mockWindows[1]] {
            mockWindowCount = count;
            mockWindows[0] = a;
            mockWindows[1] = b;
        });
        setMockWindow(0, 123, L"EVE - A");
        setMockWindow(1, 456, L"EVE - B");
        mockWindowCount = 2;
        const auto resetCapture = qScopeGuard([] {
            mockCaptureWidth = 0;
            mockCaptureHeight = 0;
            mockCaptureColors.clear();
        });
        mockCaptureWidth = 200;
        mockCaptureHeight = 100;
        mockCaptureColors.assign(200 * 100, qRgb(0, 0, 0));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* first = manager.createReplica();
        auto* second = manager.createReplica();
        auto* fasterSource = manager.createReplica();
        const WindowInfo source{123, QStringLiteral("EVE - A")};
        first->selectSource(source);
        first->setCapturedRegion(firstRegion);
        first->setStatisticsInterval(4000);
        second->selectSource(source);
        second->setCapturedRegion(QRect(190, 90, 20, 20));
        second->setStatisticsInterval(4000);
        fasterSource->selectSource({456, QStringLiteral("EVE - B")});
        fasterSource->setStatisticsInterval(1500);
        for (auto* window : {first, second, fasterSource}) {
            window->setLogicRequiredColors(defaultPixelColorTargets());
        }

        manager.findChild<QPushButton*>(QStringLiteral("collapseAllReplicas"))->click();
        auto* firstRow = manager.replicaRows().first();
        auto* estimate = firstRow->findChild<QLabel*>(QStringLiteral("replicaPerformanceEstimate"));
        QVERIFY(estimate && !estimate->isHidden());
        QVERIFY(estimate->text().contains(QStringLiteral("待获取截图尺寸")));
        QSignalSpy firstSamples(first, &ReplicaWindow::colorStatisticsChanged);
        QSignalSpy secondSamples(second, &ReplicaWindow::colorStatisticsChanged);
        QTRY_COMPARE(estimate->text(), QStringLiteral("性能预估\n捕获 4.4 kP/s · 扫描 22.7 P/s"));
        QVERIFY(!firstSamples.isEmpty() && !secondSamples.isEmpty());
        QCOMPARE(firstSamples.first().first().value<PixelStatistics>().pixelCount, qsizetype{2});
        QCOMPARE(secondSamples.first().first().value<PixelStatistics>().pixelCount, qsizetype{100});

        auto* filter = manager.findChild<QComboBox*>(QStringLiteral("replicaRegionFilter"));
        QVERIFY(filter);
        const int selected = filter->findData(firstRow->currentRegionFilterName());
        QVERIFY(selected > 0);
        filter->setCurrentIndex(selected);
        QVERIFY(manager.replicaRows().at(1)->isHidden());
        QCOMPARE(estimate->text(), QStringLiteral("性能预估\n捕获 4.4 kP/s · 扫描 22.7 P/s"));

        fasterSource->setStatisticsInterval(0);
        QTRY_COMPARE(estimate->text(), QStringLiteral("性能预估\n捕获 5.0 kP/s · 扫描 25.5 P/s"));
        manager.close();
    }

    void samplingFollowsJumpsAndDropsWorkFromBeforePause()
    {
        NativeGateway gateway(functions());
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        AudioFeedbackManager audio([](QObject* parent) { return new ControlledLogicAudioChannel(parent); });
        qint64 now = 0;
        QList<std::function<void()>> tasks;
        StatisticsCoordinator scheduler([&] { return now; },
            StatisticsCapture{[](std::uintptr_t, const QList<std::optional<QRect>>& regions) {
                return QList<std::optional<PixelStatistics>>(regions.size(), PixelStatistics{10, 2, 1});
            }}, [&](auto task) { tasks.append(std::move(task)); });
        ReplicaWindow a(1, makeReplicaWindowServices(gateway, scheduler), activation, audio);
        ReplicaWindow b(2, makeReplicaWindowServices(gateway, scheduler), activation, audio);
        ReplicaWindow border(3, makeReplicaWindowServices(gateway, scheduler), activation, audio);
        WindowColorLogicRuntime runtime(audio);
        runtime.attach("a", a.colorLogicTarget());
        runtime.attach("b", b.colorLogicTarget());
        runtime.attach("border", border.colorLogicTarget());
        for (auto* window : {&a, &b, &border}) {
            window->selectSource({123, "EVE - A"});
            window->setStatisticsInterval(1500);
        }
        auto* timer = scheduler.findChild<QTimer*>();
        QVERIFY(!timer->isActive());
        ColorRule first; first.number = 1; first.targetReplicaId = "a";
        first.windowConditions = {{QStringLiteral("红色"), ">=2", -1, "a"}};
        first.windowSwitches = {{"border", QColor(Qt::green), 2}};
        first.postTriggerAction = PostTriggerAction::Jump; first.jumpToRule = 2;
        ColorRule second; second.number = 2; second.enabled = false; second.targetReplicaId = "b";
        second.windowConditions = {{QStringLiteral("白色"), ">=2", -1, "b"}};
        runtime.configure({first, second}, {{"border", {1, 2}}});
        QSignalSpy delivered(&scheduler, &StatisticsCoordinator::statisticsReady);
        const auto finish = [&] {
            tasks.takeFirst()();
            QCoreApplication::sendPostedEvents(&scheduler, QEvent::MetaCall);
        };
        scheduler.processDue();
        QCOMPARE(tasks.size(), 1);
        runtime.setMode(DesktopPetMode::DoNotDisturb);
        QVERIFY(!timer->isActive());
        runtime.setMode(DesktopPetMode::Resident);
        finish();
        QVERIFY(delivered.isEmpty());
        scheduler.processDue();
        QVERIFY(tasks.isEmpty()); // The old capture still owns the source cooldown.
        now += 1500;
        scheduler.processDue();
        QCOMPARE(tasks.size(), 1);
        finish();
        QCOMPARE(delivered.size(), 1);
        QCOMPARE(delivered.first()[0].toULongLong(), 1u);
        QCOMPARE(delivered.first()[1].toLongLong(), 2);
        QCOMPARE(delivered.first()[2].toLongLong(), 1);
        now += 1500;
        scheduler.processDue();
        QCOMPARE(tasks.size(), 1);
        finish();
        QCOMPARE(delivered.size(), 2);
        QCOMPARE(delivered.last()[0].toULongLong(), 2u);
        emit border.sharedLogicToggleRequested();
        now += 1500;
        scheduler.processDue();
        QCOMPARE(tasks.size(), 1);
        finish();
        QCOMPARE(delivered.size(), 3);
        QCOMPARE(delivered.last()[0].toULongLong(), 1u);
        QCOMPARE(scheduler.diagnostics().failedBatches, 0u);
        QCOMPARE(scheduler.diagnostics().skippedIntervals, 0u);
        runtime.stop();
        QVERIFY(!timer->isActive());
        now += 60000;
        scheduler.processDue();
        QVERIFY(tasks.isEmpty());
    }

    void globalLogicIgnoresDisabledWindowStatistics()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* a = manager.createReplica();
        auto* b = manager.createReplica();
        a->selectSource({123, QStringLiteral("EVE - A")});
        b->selectSource({456, QStringLiteral("EVE - B")});
        auto* runtime = manager.findChild<WindowColorLogicRuntime*>();
        ColorRule rule;
        rule.number = 10; rule.targetReplicaId = "test-A";
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, "test-A"},
            {QStringLiteral("白色"), QStringLiteral("<2"), -1, "test-B"}};
        rule.postTriggerAction = PostTriggerAction::ReverseWait;
        runtime->configure({rule});
        runtime->attach("test-A", a->colorLogicTarget());
        runtime->attach("test-B", b->colorLogicTarget());
        QSignalSpy triggered(a, &ReplicaWindow::colorLogicTriggered);
        emit a->colorStatisticsChanged({10, 2, 0});
        b->setStatisticsInterval(0);
        emit b->colorStatisticsChanged({10, 0, 1});
        QCOMPARE(triggered.size(), 0);
        b->setStatisticsInterval(1500);
        emit b->colorStatisticsChanged({10, 0, 1});
        QCOMPARE(triggered.size(), 1);
        manager.close();
    }

    void logicBindingFlashesSelectedBordersForOnlyTheTriggeredAccount()
    {
        QTemporaryDir directory;
        AppConfig config;
        const QRect sampling(0, 0, 2, 1), firstBorder(2, 0, 2, 1), secondBorder(4, 0, 2, 1);
        config.regionPresets = {{QStringLiteral("采样"), sampling},
            {QStringLiteral("边框一"), firstBorder}, {QStringLiteral("边框二"), secondBorder}};
        ColorRule rule; rule.number = 1;
        rule.postTriggerAction = PostTriggerAction::Loop;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1,
            logicRegionPresetId(config.regionPresets.first())}};
        rule.windowSwitches = {{logicRegionPresetId(config.regionPresets[1]), QColor(46, 204, 64), 0},
            {logicRegionPresetId(config.regionPresets[2]), QColor(80, 160, 255), 0}};
        config.colorRules = {rule};
        LogicBindingConfig a; a.id = "A"; a.ruleNumber = 1; a.sourceTitle = "EVE - A";
        LogicBindingConfig b = a; b.id = "B"; b.sourceTitle = "EVE - B";
        config.logicBindings = {a, b};
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 123, L"EVE - A"); setMockWindow(1, 456, L"EVE - B"); mockWindowCount = 2;
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        mockWindowCount = 0;
        auto* bindings = manager.findChild<LogicBindingRuntime*>();
        const auto windowsA = bindings->windowsForBinding("A");
        const auto windowsB = bindings->windowsForBinding("B");
        QCOMPARE(windowsA.size(), 3); QCOMPARE(windowsB.size(), 3);
        const auto findSampling = [&](const QList<ReplicaWindow*>& windows) -> ReplicaWindow* {
            for (auto* window : windows) {
                if (window->capturedRegion() == std::optional<QRect>(sampling)) { return window; }
            }
            return nullptr;
        };
        auto* sampleA = findSampling(windowsA); auto* sampleB = findSampling(windowsB);
        QVERIFY(sampleA); QVERIFY(sampleB);
        const auto paintedBorder = [](ReplicaWindow* window) {
            return window->grab().toImage().pixelColor(1, 1);
        };
        const auto configuredBorder = [&](ReplicaWindow* window) {
            const auto region = window->capturedRegion();
            if (region == firstBorder) { return QColor(46, 204, 64); }
            if (region == secondBorder) { return QColor(80, 160, 255); }
            return QColor(Qt::white);
        };
        for (auto* window : windowsA + windowsB) {
            QVERIFY(!window->isFlashActive());
            QCOMPARE(paintedBorder(window), configuredBorder(window));
        }
        emit sampleA->colorStatisticsChanged({10, 2, 0});
        for (auto* window : windowsA) {
            QCOMPARE(window->isFlashActive(), window != sampleA);
            QCOMPARE(paintedBorder(window), configuredBorder(window));
        }
        for (auto* window : windowsB) {
            QVERIFY(!window->isFlashActive());
            QCOMPARE(paintedBorder(window), QColor(Qt::white));
        }
        emit sampleB->colorStatisticsChanged({10, 2, 0});
        for (auto* window : windowsB) { QCOMPARE(window->isFlashActive(), window != sampleB); }
        emit sampleA->colorStatisticsChanged({10, 0, 0});
        for (auto* window : windowsA) {
            QVERIFY(!window->isFlashActive());
            QCOMPARE(paintedBorder(window), QColor(Qt::white));
        }
        for (auto* window : windowsB) { QCOMPARE(window->isFlashActive(), window != sampleB); }
        emit sampleB->pixelStatisticsUnavailable();
        for (auto* window : windowsA + windowsB) {
            QVERIFY(!window->isFlashActive());
            QCOMPARE(paintedBorder(window), configuredBorder(window));
        }
        manager.close();
    }

    void separatelyListedStatesShareExecutionWhenMiddleClicked()
    {
        QTemporaryDir directory;
        AppConfig config;
        config.regionPresets = {{QStringLiteral("本地"), QRect(0, 0, 2, 1)}};
        const auto preset = logicRegionPresetId(config.regionPresets.first());
        ColorRule warning; warning.number = 31;
        warning.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, preset}};
        warning.windowSwitches = {{preset, QColor(46, 204, 64), 32}};
        ColorRule reverse = warning; reverse.number = 32;
        reverse.windowConditions[0].expression = QStringLiteral("<2");
        reverse.windowSwitches = {{preset, QColor(80, 160, 255), 31}};
        reverse.postTriggerAction = PostTriggerAction::Jump; reverse.jumpToRule = 31;
        config.colorRules = {warning, reverse};
        for (const auto& source : QList<WindowInfo>{{123, "EVE - A"}, {456, "EVE - B"}}) {
            for (int number : {31, 32}) {
                LogicBindingConfig binding; binding.ruleNumber = number;
                binding.sourceTitle = source.title;
                config.logicBindings.append(binding);
            }
        }
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 123, L"EVE - A"); setMockWindow(1, 456, L"EVE - B"); mockWindowCount = 2;
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        mockWindowCount = 0;
        auto* bindings = manager.findChild<LogicBindingRuntime*>();
        const auto a = bindings->windowsForBinding(config.logicBindings[0].id);
        const auto b = bindings->windowsForBinding(config.logicBindings[2].id);
        QCOMPARE(a.size(), 1); QCOMPARE(b.size(), 1);
        QCOMPARE(bindings->windowsForBinding(config.logicBindings[1].id), a);
        QCOMPARE(bindings->windowsForBinding(config.logicBindings[3].id), b);
        auto* first = a.first(); auto* second = b.first();
        QSignalSpy firstTriggered(first, &ReplicaWindow::colorLogicTriggered);
        QSignalSpy secondTriggered(second, &ReplicaWindow::colorLogicTriggered);
        emit first->colorStatisticsChanged({10, 0, 0});
        QCOMPARE(firstTriggered.size(), 0); // Reverse is a state, not another active detector.
        emit first->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(firstTriggered.size(), 1);
        QCOMPARE(firstTriggered.last()[0].toInt(), 31);
        QTest::mouseClick(first, Qt::MiddleButton);
        QCOMPARE(first->borderColor(), QColor(80, 160, 255));
        QCOMPARE(second->borderColor(), QColor(46, 204, 64));
        emit first->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(firstTriggered.size(), 1); // Old conditions cannot execute after switching.
        emit second->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(secondTriggered.size(), 1);
        QCOMPARE(secondTriggered.last()[0].toInt(), 31);
        emit first->colorStatisticsChanged({10, 0, 0});
        QCOMPARE(firstTriggered.size(), 2);
        QCOMPARE(firstTriggered.last()[0].toInt(), 32);
        QCOMPARE(first->borderColor(), QColor(46, 204, 64)); // Triggered jump shares the same state.
        emit first->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(firstTriggered.size(), 3);
        QCOMPARE(firstTriggered.last()[0].toInt(), 31);
        QTest::mouseClick(first, Qt::MiddleButton);
        QTest::mouseClick(first, Qt::MiddleButton);
        emit first->colorStatisticsChanged({10, 0, 0});
        QCOMPARE(firstTriggered.size(), 3);
        emit first->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(firstTriggered.size(), 4);
        QCOMPARE(firstTriggered.last()[0].toInt(), 31);
        manager.close();
    }

    void cancelledSharedTriggerDoesNotStartAudio()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* sample = manager.createReplica();
        sample->selectSource({123, QStringLiteral("EVE - A")});
        QList<ControlledLogicAudioChannel*> channels;
        AudioFeedbackManager audio([&](QObject* parent) {
            auto* channel = new ControlledLogicAudioChannel(parent);
            channels.append(channel);
            return channel;
        });
        WindowColorLogicRuntime runtime(audio);
        ColorRule rule;
        rule.number = 71;
        rule.targetReplicaId = QStringLiteral("sample");
        rule.triggerFeedback = TriggerFeedback::Audio;
        rule.triggerFeedbackAudio = QStringLiteral("controlled-feedback.wav");
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, rule.targetReplicaId}};
        runtime.configure({rule});
        runtime.attach(rule.targetReplicaId, sample->colorLogicTarget());
        connect(sample, &ReplicaWindow::colorLogicTriggered, &runtime, [&runtime] { runtime.configure({}); });
        QSignalSpy triggered(sample, &ReplicaWindow::colorLogicTriggered);

        emit sample->colorStatisticsChanged({10, 2, 0});

        QCOMPARE(triggered.size(), 1);
        QVERIFY(runtime.pending_.isEmpty());
        for (const auto* channel : channels) { QCOMPARE(channel->attempt, quint64{0}); }
        runtime.stop();
        manager.close();
    }

    void reverseWaitStopsFlashingAfterFeedback_data()
    {
        QTest::addColumn<int>("feedback");
        QTest::newRow("none") << static_cast<int>(TriggerFeedback::None);
        QTest::newRow("audio") << static_cast<int>(TriggerFeedback::Audio);
        QTest::newRow("popup") << static_cast<int>(TriggerFeedback::Popup);
    }

    void reverseWaitStopsFlashingAfterFeedback()
    {
        QFETCH(int, feedback);
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* sample = manager.createReplica();
        auto* border = manager.createReplica();
        sample->selectSource({123, QStringLiteral("EVE - A")});
        border->selectSource({123, QStringLiteral("EVE - A")});
        sample->hide();
        QList<ControlledLogicAudioChannel*> channels;
        AudioFeedbackManager audio([&](QObject* parent) {
            auto* channel = new ControlledLogicAudioChannel(parent);
            channels.append(channel);
            return channel;
        });
        WindowColorLogicRuntime runtime(audio);
        ColorRule rule; rule.number = 71; rule.targetReplicaId = "sample";
        rule.postTriggerAction = PostTriggerAction::ReverseWait;
        rule.triggerFeedback = static_cast<TriggerFeedback>(feedback);
        rule.triggerFeedbackAudio = QStringLiteral("controlled-feedback.wav");
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, "sample"}};
        const QColor color(46, 204, 64);
        rule.windowSwitches = {{"border", color, 0}};
        runtime.configure({rule});
        runtime.attach("sample", sample->colorLogicTarget());
        runtime.attach("border", border->colorLogicTarget());
        bool publishedBeforeFeedback = false;
        connect(sample, &ReplicaWindow::colorLogicTriggered, &runtime, [&] {
            publishedBeforeFeedback = runtime.accountTriggerHistory_.labels().contains(123);
        });
        QSignalSpy triggered(sample, &ReplicaWindow::colorLogicTriggered);
        const auto completeFeedback = [&] {
            if (rule.triggerFeedback == TriggerFeedback::Audio) {
                emit channels.first()->playbackFinished(channels.first()->attempt);
            } else if (rule.triggerFeedback == TriggerFeedback::Popup) {
                QTest::mouseClick(sample, Qt::LeftButton);
            }
        };
        emit sample->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
        QVERIFY(publishedBeforeFeedback);
        QVERIFY(runtime.accountTriggerHistory_.labels().contains(123)); // Eligible while feedback is still pending.
        const auto remaining = runtime.accountTriggerHistory_.nextExpiry().value_or(0) - runtime.clock_.elapsed();
        QVERIFY(remaining > 9500 && remaining <= 10000);
        QCOMPARE(border->isFlashActive(), rule.triggerFeedback != TriggerFeedback::None);
        completeFeedback();
        QTRY_VERIFY(!border->isFlashActive());
        QVERIFY(runtime.accountTriggerHistory_.labels().contains(123));
        QCOMPARE(border->borderColor(), color);
        emit sample->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1); // Completion cannot rearm while the condition stays true.
        QVERIFY(!border->isFlashActive());
        emit sample->colorStatisticsChanged({10, 0, 0});
        emit sample->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 2);
        QCOMPARE(border->isFlashActive(), rule.triggerFeedback != TriggerFeedback::None);
        completeFeedback();
        QTRY_VERIFY(!border->isFlashActive());
        QCOMPARE(border->borderColor(), color);
        runtime.stop();
        manager.close();
    }

    void sharedLogicWakesOnlyForSampleAndAccountExpiry()
    {
        NativeGateway gateway(functions());
        ActivationCoordinator activation([](std::uintptr_t hwnd) { return hwnd; });
        StatisticsCoordinator statistics(
            gateway.statisticsCaptureFunction(), gateway.frameCaptureFunction());
        statistics.stop(); // Deliver controlled samples without background captures.
        AudioFeedbackManager audio([](QObject* parent) {
            return new ControlledLogicAudioChannel(parent);
        });
        ReplicaWindow sample(1, makeReplicaWindowServices(gateway, statistics), activation, audio);
        sample.selectSource({123, QStringLiteral("EVE - A")});
        WindowColorLogicRuntime runtime(audio);
        ColorRule first;
        first.number = 1;
        first.targetReplicaId = "sample";
        first.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=5"), -1, "sample"}};
        first.windowSwitches = {{"sample", QColor(Qt::green), 0}};
        ColorRule second = first;
        second.number = 2;
        second.windowConditions[0].expression = ">=2";
        second.windowSwitches = {{"sample", QColor(Qt::blue), 0}};
        second.triggerFeedback = TriggerFeedback::Audio;
        second.triggerFeedbackAudio = QStringLiteral("controlled-feedback.wav");
        runtime.configure({first, second});
        runtime.attach("sample", sample.colorLogicTarget());
        QVERIFY(runtime.timer_.isSingleShot());
        QVERIFY(!runtime.timer_.isActive());
        emit sample.colorStatisticsChanged({10, 2, 0});
        QVERIFY(runtime.timer_.isActive());
        QCOMPARE(sample.borderColor(), QColor(Qt::blue));
        QVERIFY(sample.isFlashActive());
        QCOMPARE(runtime.pending_.size(), 1);

        // Shorten the sample lifetime independently of the account label.
        runtime.engine_.observe("sample", {10, 2, 0}, runtime.clock_.elapsed(), 30);
        runtime.refresh();
        QTRY_VERIFY_WITH_TIMEOUT(runtime.pending_.isEmpty(), 1500);
        QVERIFY(!sample.isFlashActive());
        QCOMPARE(sample.borderColor(), QColor(Qt::green));
        auto& history = runtime.accountTriggerHistory_;
        QVERIFY(history.labels().contains(123));
        QVERIFY(runtime.timer_.isActive());
        history.record(second, 123, runtime.clock_.elapsed() - AccountTriggerHistory::kRetentionMs + 30);
        runtime.refresh();
        QTRY_VERIFY_WITH_TIMEOUT(history.labels().isEmpty(), 1500);
        QVERIFY(!runtime.timer_.isActive());

        emit sample.colorStatisticsChanged({10, 2, 0});
        QVERIFY(history.labels().contains(123));
        sample.selectSource({456, QStringLiteral("EVE - B")});
        QVERIFY(history.labels().isEmpty());
        QVERIFY(!runtime.timer_.isActive());
        runtime.stop();
    }

    void sharedLogicBorderAndMiddleClickSwitchBetweenRules()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* window = manager.createReplica();
        window->selectSource({123, QStringLiteral("EVE - A")});
        auto* runtime = manager.findChild<WindowColorLogicRuntime*>();

        ColorRule warning;
        warning.number = 31;
        warning.targetReplicaId = "test-A";
        warning.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, "test-A"}};
        warning.windowSwitches = {{"test-A", QColor(46, 204, 64), 32}};
        warning.postTriggerAction = PostTriggerAction::ReverseWait;
        ColorRule reverse = warning;
        reverse.number = 32;
        reverse.enabled = false;
        reverse.windowConditions[0].expression = QStringLiteral("<2");
        reverse.windowSwitches = {{"test-A", QColor(80, 160, 255), 0}};

        runtime->configure({warning, reverse}, {{"test-A", {31, 32}}});
        runtime->attach("test-A", window->colorLogicTarget());
        QSignalSpy triggered(window, &ReplicaWindow::colorLogicTriggered);
        QCOMPARE(window->borderColor(), QColor(46, 204, 64));
        QVERIFY(!window->isFlashActive());
        emit window->colorStatisticsChanged({10, 0, 0});
        QCOMPARE(triggered.size(), 0);
        QCOMPARE(window->borderColor(), QColor(46, 204, 64));
        QVERIFY(!window->isFlashActive());

        emit window->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
        QCOMPARE(triggered.first()[0].toInt(), 31);
        QCOMPARE(window->borderColor(), QColor(46, 204, 64));
        QVERIFY(!window->isFlashActive());
        emit window->colorStatisticsChanged({10, 0, 0});
        QVERIFY(!window->isFlashActive());
        QCOMPARE(window->borderColor(), QColor(46, 204, 64));

        QTest::mouseClick(window, Qt::MiddleButton);
        QCOMPARE(window->borderColor(), QColor(80, 160, 255));
        QVERIFY(!window->isFlashActive());
        emit window->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
        emit window->colorStatisticsChanged({10, 0, 0});
        QCOMPARE(triggered.size(), 2);
        QCOMPARE(triggered.last()[0].toInt(), 32);
        QCOMPARE(window->borderColor(), QColor(80, 160, 255));
        QVERIFY(!window->isFlashActive());

        QTest::mouseClick(window, Qt::MiddleButton);
        QCOMPARE(window->borderColor(), QColor(46, 204, 64));
        QVERIFY(!window->isFlashActive());
        emit window->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 3);
        QCOMPARE(triggered.last()[0].toInt(), 31);
        QCOMPARE(window->borderColor(), QColor(46, 204, 64));
        QVERIFY(!window->isFlashActive());
        manager.close();
    }


    void colorLogicChoicesUseRegionPresetsWithoutAnySmallWindows()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        const QRect region(10, 20, 100, 50);
        config.regionPresets = {{QStringLiteral("护盾"), region}, {QStringLiteral("本地"), region}};
        ColorRule rule; rule.number = 1;
        rule.targetReplicaId = logicRegionPresetId(config.regionPresets[1]);
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1,
            logicRegionPresetId(config.regionPresets.first())}};
        config.colorRules = {rule};
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        QVERIFY(manager.replicaWindows().isEmpty());
        auto* table = manager.findChild<QTableWidget*>(QStringLiteral("colorRuleTable"));
        QVERIFY(table->item(0, 2)->text().startsWith(QStringLiteral("护盾：")));
        QCOMPARE(table->item(0, 4)->text(), QStringLiteral("无"));
        QTimer::singleShot(0, [] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto* condition = dialog->findChild<QComboBox*>(QStringLiteral("conditionWindow1"));
            QCOMPARE(condition->currentText(), QStringLiteral("护盾"));
            QCOMPARE(condition->count(), 3); // Both presets remain distinct even with equal rectangles.
            QCOMPARE(condition->itemText(2), QStringLiteral("本地"));
            QVERIFY(!dialog->findChild<QComboBox*>(QStringLiteral("logicTargetWindow")));
            auto* tabs = dialog->findChild<QTabWidget*>(QStringLiteral("colorRuleEditorTabs"));
            QVERIFY(tabs);
            QCOMPARE(tabs->tabText(1), QStringLiteral("状态切换设置"));
            dialog->grab().save(QCoreApplication::applicationDirPath() + QStringLiteral("/region-logic-dialog.png"));
            dialog->reject();
        });
        manager.findChild<ColorRuleController*>()->editColorRuleNumber(1);
    }

    void customWindowChoiceFallsBackToCoordinates()
    {
        ReplicaConfig replica; replica.capturedRegion = QRect(10, 20, 100, 50);
        const auto custom = colorLogicReplicaLabel(replica, 0, {});
        QVERIFY(custom.contains(QStringLiteral("自定义 (10,20) 100×50")));
        replica.capturedRegion = {};
        QVERIFY(colorLogicReplicaLabel(replica, 0, {}).contains(QStringLiteral("完整窗口")));
    }

    void conditionGroupsScrollWithTheWholeLogicPage()
    {
        QTimer::singleShot(0, [] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog] { dialog->reject(); });
            dialog->setStyleSheet(appStyleSheet(AppTheme::Black));
            dialog->resize(800, 650);
            auto* tabs = dialog->findChild<QTabWidget*>(QStringLiteral("colorRuleEditorTabs"));
            QVERIFY(tabs);
            auto* scroll = qobject_cast<QScrollArea*>(tabs->widget(0));
            QVERIFY(scroll);
            QVERIFY(scroll->findChildren<QScrollArea*>().isEmpty());
            auto* buttons = dialog->findChild<QDialogButtonBox*>();
            QVERIFY(buttons && !scroll->isAncestorOf(buttons));
            auto* add = scroll->findChild<QPushButton*>(QStringLiteral("addWindowCondition"));
            QVERIFY(add);
            for (int i = 0; i < 5; ++i) { add->click(); }
            QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
            const auto groups = scroll->findChildren<QGroupBox*>(QStringLiteral("colorRuleConditionGroup"));
            QCOMPARE(groups.size(), 6);
            auto* last = groups.last();
            QVERIFY(last->findChild<QComboBox*>(QStringLiteral("conditionWindow6")));
            QVERIFY(last->findChild<QComboBox*>(QStringLiteral("triggerCondition6Pixel")));
            QVERIFY(last->findChild<QSpinBox*>(QStringLiteral("triggerCondition6LowerValue")));
            QVERIFY(last->findChild<QSpinBox*>(QStringLiteral("triggerCondition6UpperValue")));
            QTRY_VERIFY(scroll->viewport()->rect().contains(
                QRect(last->mapTo(scroll->viewport(), QPoint()), last->size())));
            scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
            QVERIFY(buttons->button(QDialogButtonBox::Save)->isVisible());
        });
        QVERIFY(!promptColorRule(nullptr, {}, {}, {}).has_value());
    }

    void windowConditionEditorAddsAndRemovesSlots()
    {
        ReplicaConfig a; a.id = "A";
        ReplicaConfig b; b.id = "B";
        ColorRule initial;
        initial.number = 7;
        initial.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, "A"},
            {QStringLiteral("白色"), QStringLiteral("<2"), -1, "B"}};
        initial.targetReplicaId = "A";
        a.capturedRegion = QRect(10, 20, 100, 50);
        b.capturedRegion = QRect(30, 40, 120, 60);
        QTimer::singleShot(0, [] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QVERIFY(!dialog->findChild<QComboBox*>(QStringLiteral("colorRulePriority")));
            QVERIFY(dialog->findChild<QComboBox*>(QStringLiteral("conditionWindow1"))->currentText().contains(QStringLiteral("护盾")));
            QVERIFY(dialog->findChild<QComboBox*>(QStringLiteral("conditionWindow2"))->currentText().contains(QStringLiteral("本地")));
            QVERIFY(!dialog->findChild<QComboBox*>(QStringLiteral("logicTargetWindow")));
            QCOMPARE(dialog->findChild<QComboBox*>(QStringLiteral("conditionWindow1"))->currentData().toString(), QStringLiteral("A"));
            QCOMPARE(dialog->findChild<QComboBox*>(QStringLiteral("conditionWindow2"))->currentData().toString(), QStringLiteral("B"));
            dialog->findChild<QPushButton*>(QStringLiteral("addWindowCondition"))->click();
            auto* third = dialog->findChild<QComboBox*>(QStringLiteral("conditionWindow3"));
            QVERIFY(third);
            const auto removeButtons = third->parentWidget()->findChildren<QPushButton*>();
            for (auto* button : removeButtons) {
                if (button->text() == QStringLiteral("移除条件")) { button->click(); break; }
            }
            auto* tabs = dialog->findChild<QTabWidget*>(QStringLiteral("colorRuleEditorTabs"));
            QCOMPARE(tabs->tabText(1), QStringLiteral("状态切换设置"));
            tabs->setCurrentIndex(1);
            dialog->findChild<QCheckBox*>(QStringLiteral("switchBorderEnabled1"))->setChecked(true);
            auto* middle = dialog->findChild<QComboBox*>(QStringLiteral("triggeredSwitchRule"));
            middle->setCurrentIndex(middle->findData(9));
            dialog->grab().save(QCoreApplication::applicationDirPath() + QStringLiteral("/window-logic-dialog.png"));
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
        });
        ColorRule alternate; alternate.number = 9; alternate.note = QStringLiteral("反预警");
        const auto edited = promptColorRule(nullptr, initial, {a, b}, {alternate},
            {{"A", QStringLiteral("护盾")}, {"B", QStringLiteral("本地")}});
        QVERIFY(edited);
        QCOMPARE(edited->windowConditions.size(), 2);
        QCOMPARE(edited->targetReplicaId, QStringLiteral("A"));
        QCOMPARE(edited->windowConditions, initial.windowConditions);
        QCOMPARE(edited->windowSwitches.size(), 2);
        QCOMPARE(edited->windowSwitches.first().replicaId, QStringLiteral("A"));
        QCOMPARE(edited->windowSwitches.first().borderColor, QColor(255, 80, 80));
        QCOMPARE(edited->windowSwitches.first().middleClickRule, 9);
        QCOMPARE(edited->windowSwitches.last().middleClickRule, 9);
        QCOMPARE(edited->jumpToRule, 9);
    }

    void savedColorTolerancesSurviveRemovalOfSettingsDialog()
    {
        const QString path = freshConfigPath();
        JsonConfigStore store(path);
        AppConfig initial;
        initial.colorTolerances = {{QStringLiteral("#123456"), 12}};
        const QList<PixelColorTarget> expected{{QStringLiteral("#ffaa00"), 7}};
        initial.regionPresets = {{QStringLiteral("护盾"), QRect(0, 0, 20, 10), 1500, expected}};
        ReplicaConfig replica;
        replica.statisticsIntervalMs = 0;
        replica.capturedRegion = initial.regionPresets.first().region;
        initial.replicas = {replica, replica};
        initial.replicas[1].id = "second-window";
        QString error;
        QVERIFY2(store.save(initial, &error), qPrintable(error));
        NativeGateway gateway(functions());
        {
            MainWindow manager(gateway, path);
            for (auto* row : manager.replicaRows()) {
                QVERIFY(row->statisticsColors().isEmpty());
                QVERIFY(!row->findChild<QPushButton*>(QStringLiteral("statisticsColors")));
            }
            QVERIFY(!manager.findChild<QPushButton*>(QStringLiteral("colorToleranceSettings")));
            for (auto* window : manager.replicaWindows()) {
                QCOMPARE(window->statisticsColors(), expected);
            }
            manager.close();
        }
        AppConfig saved;
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        QCOMPARE(saved.colorTolerances, initial.colorTolerances);
        QCOMPARE(saved.regionPresets.first().colorTolerances, expected);
        MainWindow restored(gateway, path);
        for (auto* row : restored.replicaRows()) { QVERIFY(row->statisticsColors().isEmpty()); }
        for (auto* window : restored.replicaWindows()) { QCOMPARE(window->statisticsColors(), expected); }
    }

    void conditionBoundsRelationRestoresAndSaves()
    {
        ReplicaConfig replica; replica.id = "A";
        ColorRule initial; initial.number = 1;
        initial.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">100|<10"), -1, "A"}};
        for (auto relation : {TriggerConditionRelation::Or, TriggerConditionRelation::And}) {
            QTimer::singleShot(0, [relation] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()); QVERIFY(dialog);
                auto* bounds = dialog->findChild<QComboBox*>(QStringLiteral("triggerCondition1BoundsRelation"));
                QVERIFY(bounds); QVERIFY(bounds->isEnabled());
                QCOMPARE(bounds->currentData().toInt(), static_cast<int>(TriggerConditionRelation::Or));
                QCOMPARE(dialog->findChild<QSpinBox*>(QStringLiteral("triggerCondition1LowerValue"))->value(), 100);
                QCOMPARE(dialog->findChild<QSpinBox*>(QStringLiteral("triggerCondition1UpperValue"))->value(), 10);
                bounds->setCurrentIndex(bounds->findData(static_cast<int>(relation)));
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
            });
            const auto edited = promptColorRule(nullptr, initial, {replica}, {}, {{"A", QStringLiteral("护盾")}});
            QVERIFY(edited);
            QCOMPARE(edited->windowConditions.first().expression, relation == TriggerConditionRelation::Or
                ? QStringLiteral(">100|<10") : QStringLiteral(">100&<10"));
        }
    }

    void stateSwitchSettingsShareOneTargetForManualAndTriggeredTransitions()
    {
        ReplicaConfig replica; replica.id = "A";
        ColorRule initial; initial.number = 1;
        initial.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, replica.id}};
        ColorRule other; other.number = 9; other.note = QStringLiteral("反预警");
        for (const auto effect : {PostTriggerAction::Loop, PostTriggerAction::ReverseWait, PostTriggerAction::Jump}) {
            QTimer::singleShot(0, [effect] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()); QVERIFY(dialog);
                auto* tabs = dialog->findChild<QTabWidget*>(QStringLiteral("colorRuleEditorTabs"));
                QCOMPARE(tabs->tabText(1), QStringLiteral("状态切换设置"));
                auto* action = dialog->findChild<QComboBox*>(QStringLiteral("postTriggerAction"));
                auto* target = dialog->findChild<QComboBox*>(QStringLiteral("triggeredSwitchRule"));
                QVERIFY(action); QVERIFY(target);
                QVERIFY(tabs->widget(1)->isAncestorOf(action));
                QVERIFY(tabs->widget(1)->isAncestorOf(target));
                QVERIFY(!dialog->findChild<QComboBox*>(QStringLiteral("switchMiddleRule1")));
                QCOMPARE(action->count(), 3);
                action->setCurrentIndex(action->findData(static_cast<int>(effect)));
                QVERIFY(target->isEnabled());
                auto* save = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save);
                if (effect == PostTriggerAction::Jump) {
                    save->click();
                    QCOMPARE(tabs->currentIndex(), 1);
                    QVERIFY(dialog->findChild<QLabel*>(QStringLiteral("stateSwitchError"))->isVisible());
                    QVERIFY(!qobject_cast<QMessageBox*>(QApplication::activeModalWidget()));
                }
                target->setCurrentIndex(target->findData(9));
                save->click();
            });
            const auto edited = promptColorRule(nullptr, initial, {replica}, {other}, {{"A", QStringLiteral("护盾")}});
            QVERIFY(edited);
            QCOMPARE(edited->postTriggerAction, effect);
            QCOMPARE(edited->jumpToRule, 9);
            QCOMPARE(edited->windowSwitches.size(), 1);
            QCOMPARE(edited->windowSwitches.first().middleClickRule, 9);
        }
        initial.windowSwitches = {{"A", QColor(46, 204, 64), 9}};
        QTimer::singleShot(0, [] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()); QVERIFY(dialog);
            auto* target = dialog->findChild<QComboBox*>(QStringLiteral("triggeredSwitchRule"));
            QCOMPARE(target->currentData().toInt(), 9);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
        });
        const auto restored = promptColorRule(nullptr, initial, {replica}, {other}, {{"A", QStringLiteral("护盾")}});
        QVERIFY(restored);
        QCOMPARE(restored->windowSwitches, initial.windowSwitches);
    }

    void conditionColorEditorValidatesAndSavesCustomRgb()
    {
        PixelColorEditor editor(QStringLiteral("#AbCdEf"));
        QCOMPARE(editor.selectedColor(), QStringLiteral("#abcdef"));
        editor.combo()->setCurrentText(QStringLiteral("bad color"));
        QVERIFY(editor.selectedColor().isEmpty());
        ColorRule initial;
        initial.number = 3;
        initial.triggerCondition1 = {QStringLiteral("#123456"), QStringLiteral(">=2"), 12};
        QTimer::singleShot(0, [] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto* color = dialog->findChild<QComboBox*>(QStringLiteral("triggerCondition1Pixel"));
            QVERIFY(color);
            QCOMPARE(color->currentText(), QStringLiteral("#123456"));
            color->setCurrentText(QStringLiteral("#00ff00"));
            auto* buttons = dialog->findChild<QDialogButtonBox*>();
            buttons->button(QDialogButtonBox::Save)->click();
        });
        ReplicaConfig replica; replica.id = QStringLiteral("dialog-window");
        initial.targetReplicaId = replica.id;
        if (initial.triggerCondition1.isEmpty()) {
            initial.triggerCondition1 = {QStringLiteral("红色"), QStringLiteral(">=2")};
        }
        initial.triggerCondition1.replicaId = replica.id;
        const auto edited = promptColorRule(nullptr, initial, {replica}, {}, {{replica.id, QStringLiteral("测试区域")}});
        QVERIFY(edited.has_value());
        QCOMPARE(edited->windowConditions.first().pixel, QStringLiteral("#00ff00"));
        QCOMPARE(edited->windowConditions.first().tolerance, -1);
        QCOMPARE(edited->windowConditions.first().expression, QStringLiteral(">=2"));
    }

    void colorRuleDialogEnablesRestoresAndDisablesTriggerLimit()
    {
        ReplicaConfig replica;
        replica.id = QStringLiteral("shield");
        ColorRule rule;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, replica.id}};
        for (const bool enable : {true, false}) {
            QTimer::singleShot(0, [enable] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(2000, dialog, &QDialog::reject);
                auto* check = dialog->findChild<QCheckBox*>(QStringLiteral("triggerLimitEnabled"));
                auto* seconds = dialog->findChild<QSpinBox*>(QStringLiteral("triggerLimitSeconds"));
                auto* count = dialog->findChild<QSpinBox*>(QStringLiteral("triggerLimitCount"));
                QVERIFY(check && seconds && count);
                QCOMPARE(check->isChecked(), !enable);
                QCOMPARE(seconds->value(), enable ? 60 : 90);
                QCOMPARE(count->value(), enable ? 1 : 2);
                check->click();
                QCOMPARE(seconds->isEnabled(), enable);
                QCOMPARE(count->isEnabled(), enable);
                if (enable) {
                    seconds->setValue(90);
                    count->setValue(2);
                }
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
            });
            const auto edited = promptColorRule(nullptr, rule, {replica}, {}, {{replica.id, QStringLiteral("护盾")}});
            QVERIFY(edited);
            rule = *edited;
            QCOMPARE(rule.triggerLimitSeconds, 90);
            QCOMPARE(rule.triggerLimitCount, enable ? 2 : 0);
        }
    }

    void colorRuleDialogRestoresAndSavesConditionRelation_data()
    {
        QTest::addColumn<bool>("initialOr");
        QTest::newRow("and-to-or") << false;
        QTest::newRow("or-to-and") << true;
    }

    void colorRuleDialogRestoresAndSavesConditionRelation()
    {
        QFETCH(bool, initialOr);
        ColorRule initial;
        initial.triggerConditionRelation = initialOr ? TriggerConditionRelation::Or : TriggerConditionRelation::And;
        QTimer::singleShot(0, [initialOr] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto* relation = dialog->findChild<QComboBox*>(QStringLiteral("triggerConditionRelation"));
            QVERIFY(relation);
            QCOMPARE(relation->count(), 2);
            QCOMPARE(relation->currentData().toInt(), static_cast<int>(
                initialOr ? TriggerConditionRelation::Or : TriggerConditionRelation::And));
            relation->setCurrentIndex(relation->findData(static_cast<int>(
                initialOr ? TriggerConditionRelation::And : TriggerConditionRelation::Or)));
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save)->click();
        });
        ReplicaConfig replica; replica.id = QStringLiteral("dialog-window");
        initial.targetReplicaId = replica.id;
        if (initial.triggerCondition1.isEmpty()) {
            initial.triggerCondition1 = {QStringLiteral("红色"), QStringLiteral(">=2")};
        }
        initial.triggerCondition1.replicaId = replica.id;
        const auto edited = promptColorRule(nullptr, initial, {replica}, {}, {{replica.id, QStringLiteral("测试区域")}});
        QVERIFY(edited);
        QCOMPARE(edited->triggerConditionRelation,
                 initialOr ? TriggerConditionRelation::And : TriggerConditionRelation::Or);
    }

    void replicaRowShowsThreePresetsAndCanDisplayCustomColorCounts()
    {
        ReplicaRow row(1);
        row.setStatisticsColors(defaultPixelColorTargets());
        row.show();
        QVERIFY(row.statisticsColors() == defaultPixelColorTargets());
        auto* blue = row.findChild<QLabel*>(QStringLiteral("bluePixelPercentage"));
        QVERIFY(blue);
        row.setColorStatistics(PixelStatistics{10, 1, 2, 3});
        QCOMPARE(blue->text(), QStringLiteral("蓝色像素：3"));
        row.setStatisticsColors({{QStringLiteral("#123456"), 12}});
        QImage image(2, 1, QImage::Format_RGB32);
        image.fill(QColor(QStringLiteral("#123456")));
        row.setColorStatistics(calculatePixelStatistics(image, std::nullopt, row.statisticsColors()));
        auto* label = row.findChild<QLabel*>(QStringLiteral("customPixelCount0"));
        QVERIFY(label);
        QCOMPARE(label->text(), QStringLiteral("蓝色*像素：2"));
        QVERIFY(label->toolTip().contains(QStringLiteral("#123456")));
        row.clearPixelStatistics();
        QCOMPARE(label->text(), QStringLiteral("蓝色*像素：--"));
    }

    void copiedStateAndHiddenGeometryEditsPersistFromTheController()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig initial;
        initial.colorRules.append({1, QStringLiteral("rule"), QStringLiteral("红色"),
            QStringLiteral(">=2"), TriggerFeedback::None, {}, PostTriggerAction::ReverseWait});
        QString error;
        QVERIFY2(store.save(initial, &error), qPrintable(error));
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* original = manager.createReplica();
        original->selectSource({123, QStringLiteral("EVE - Alpha")});
        original->setStatisticsInterval(0);
        original->setCapturedRegion(QRect(100, 100, 80, 40));
        original->setColorLogicSlot(1, 1);
        original->setColorLogicEnabled(true);
        original->setColorLogicSlotColor(1, QColor(QStringLiteral("#123456")));
        original->moveTo(QPoint(70, 60));
        auto* copy = manager.duplicateReplica(original->replicaId());
        QVERIFY(copy != nullptr);
        QVERIFY(copy->pos() != original->pos());
        QVERIFY(!copy->colorLogicEnabled());
        QCoreApplication::processEvents();
        auto* row = manager.replicaRows().last();
        row->setVisibilityChecked(false);
        row->positionEditRequested(QPoint(111, 222));
        row->scalePercentageEdited(200.0);
        const auto acceptedSize = copy->size();
        QTest::qWait(650);
        AppConfig actual;
        QVERIFY2(store.load(actual, &error), qPrintable(error));
        QCOMPARE(actual.replicas.size(), 2);
        const auto copied = actual.replicas.last();
        QCOMPARE(copied.sourceTitle, QStringLiteral("EVE - Alpha"));
        QCOMPARE(copied.position, QPoint(111, 222));
        QCOMPARE(copied.size, acceptedSize);
        QCOMPARE(copied.capturedRegion, QRect(100, 100, 80, 40));
        QCOMPARE(copied.colorLogicSlotRule[0], 0);
        QVERIFY(!copied.colorLogicEnabled);
        QVERIFY(copied.id != actual.replicas.first().id);
        QVERIFY(!copied.visible);
    }
    void autosavingGeometryDoesNotCancelAnActivationRequest()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        // This test checks persistence, so real keyboard/mouse input must not gate activation.
        manager.findChild<QuickSwitchService*>()->stop();
        manager.services_.activation.setAutomaticActivationMouseQuietPeriodMs(100);
        auto* replica = manager.createReplica();
        replica->selectSource({123, QStringLiteral("EVE - Alpha")});
        replica->setStatisticsInterval(0);
        const int before = mockActivationCount.load();
        manager.services_.activation.queueAutomaticActivation(replica->replicaId(), 123, 0);
        replica->moveTo(QPoint(234, 345));
        QTest::qWait(650);
        manager.services_.activation.flushAutomaticActivations();
        QTRY_COMPARE(mockActivationCount.load(), before + 1);
    }

    void persistenceUsesLatestSnapshotAndFlushesOnceOnClose()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        AppConfig config;
        ReplicaController replicas;
        ConfigurationPersistenceCoordinator persistence(directory.path(), config, replicas);
        QString error;
        QVERIFY2(persistence.load(&error), qPrintable(error));
        auto* timer = persistence.findChild<QTimer*>();
        QVERIFY(timer);
        QCOMPARE(timer->interval(), 500);
        QVERIFY(timer->isSingleShot());
        persistence.schedule(true);
        QVERIFY(!timer->isActive());

        persistence.schedule(false);
        const auto firstTimer = timer->id();
        persistence.schedule(false);
        QVERIFY(timer->isActive());
        QVERIFY(timer->id() != firstTimer);
        ReplicaConfig pending;
        pending.sourceTitle = QStringLiteral("EVE - Offline");
        replicas.appendDormant(pending);
        QTRY_VERIFY(!timer->isActive());
        JsonConfigStore store(directory.path());
        AppConfig saved;
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        QCOMPARE(saved.replicas.size(), 1);
        QCOMPARE(saved.replicas.first().sourceTitle, pending.sourceTitle);

        persistence.schedule(false);
        config.keepInTray = true;
        persistence.saveNow();
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        QVERIFY(saved.keepInTray);
        QVERIFY(timer->isActive());
        config.keepInTray = false;
        persistence.saveOnClose();
        QVERIFY(!timer->isActive());
        replicas.clearDormant();
        persistence.schedule(false);
        persistence.saveOnClose();
        QVERIFY(!timer->isActive());
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        QVERIFY(!saved.keepInTray);
        QCOMPARE(saved.replicas.size(), 1);
    }

    void rebuildCancelsPendingSaveAndSchedulesTheRestoredSnapshot()
    {
        QTemporaryDir directory;
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* timer = manager.services_.persistence.findChild<QTimer*>();
        QVERIFY(timer);
        timer->setInterval(60000);
        static_cast<void>(manager.createReplica());
        QVERIFY(timer->isActive());
        bool cancelledDuringRestore = false;
        connect(&manager.services_.restore, &ReplicaRestoreCoordinator::workspaceRestored,
            &manager, [&] { cancelledDuringRestore = !timer->isActive(); });
        manager.services_.config.replicas = {ReplicaConfig{}};
        manager.rebuildReplicas();
        QVERIFY(cancelledDuringRestore);
        QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
        QVERIFY(timer->isActive());
    }

    void repeatedRebuildRetiresOldReplicasWithoutDispatchingQueuedEvents()
    {
        NativeGateway gateway(functions());
        bool dispatched = false;
        MainWindow manager(gateway, freshConfigPath());
        QPointer<ReplicaWindow> first = manager.createReplica();
        static_cast<void>(manager.createReplica());
        manager.services_.config.replicas = manager.services_.replicas.snapshot();
        QSignalSpy removed(&manager.services_.workspace, &ReplicaLifecycleCoordinator::replicasRemoved);

        // A queued edit on a retired row must never reach the replacement window.
        auto* oldRow = manager.registry().row(first->replicaId());
        QVERIFY(QMetaObject::invokeMethod(oldRow, [oldRow] {
            emit oldRow->regionPresetSelected(RegionPreset{QStringLiteral("retired"), QRect(1, 2, 30, 40), 1500});
        }, Qt::QueuedConnection));
        QVERIFY(first->close());
        QVERIFY(QMetaObject::invokeMethod(&manager, [&] { dispatched = true; }, Qt::QueuedConnection));
        for (int pass = 1; pass <= 2; ++pass) {
            const auto previous = manager.services_.replicas.ids();
            manager.rebuildReplicas();
            QVERIFY(!dispatched);
            QCOMPARE(removed.count(), pass);
            QCOMPARE(removed.last().first().value<QList<ReplicaId>>(), previous);
            QCOMPARE(manager.activeReplicaCount(), std::size_t{2});
            QCOMPARE(manager.registry().size(), 2);
        }
        QVERIFY(first.isNull());
        const auto windows = manager.replicaWindows();
        const auto rows = manager.replicaRows();
        const auto restored = manager.services_.replicas.snapshot();
        QCOMPARE(windows.size(), 2);
        QCOMPARE(rows.size(), 2);

        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QVERIFY(dispatched);
        QTRY_COMPARE(manager.findChildren<ReplicaRow*>().size(), 2);
        QCOMPARE(removed.count(), 2);
        QCOMPARE(manager.replicaWindows(), windows);
        QCOMPARE(manager.replicaRows(), rows);
        QCOMPARE(manager.services_.replicas.snapshot(), restored);
        for (auto* row : rows) { QVERIFY(row->currentRegionPresetName() != QStringLiteral("retired")); }
    }

    void failedLoadBlocksAllWritesEvenAfterFileRepair()
    {
        QTemporaryDir directory;
        QFile file(directory.filePath(QStringLiteral("replicas.json")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QVERIFY(file.write("{broken") > 0);
        file.close();
        AppConfig config;
        ReplicaController replicas;
        ConfigurationPersistenceCoordinator persistence(directory.path(), config, replicas);
        QString error;
        QVERIFY(!persistence.load(&error));
        QVERIFY(file.remove());
        QSignalSpy blocked(&persistence, &ConfigurationPersistenceCoordinator::writeBlocked);
        persistence.saveNow();
        QCOMPARE(blocked.size(), 1);
        persistence.schedule(false);
        QTRY_COMPARE(blocked.size(), 2);
        persistence.saveOnClose();
        QCOMPARE(blocked.size(), 3);
        QVERIFY(!file.exists());
    }

    void trayCloseKeepsWorkspaceAndDirectDestructionCancelsPendingSave()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        config.keepInTray = true;
        QVERIFY(store.save(config));
        NativeGateway gateway(functions());
        QPointer<ReplicaWindow> replica;
        {
            MainWindow manager(gateway, directory.path());
            replica = manager.createReplica();
            auto* timer = manager.services_.persistence.findChild<QTimer*>();
            QVERIFY(timer && timer->isActive());
            bool disabled = false;
            // Supply tray availability independently of the offscreen platform.
            QCOMPARE(manager.shutdown_.close(true, [&] { disabled = true; }),
                ApplicationShutdown::Result::Hide);
            QVERIFY(!disabled);
            QVERIFY(!manager.shutdown_.closing());
            QVERIFY(timer->isActive());
            QVERIFY(replica);
        }
        QVERIFY(replica.isNull());
        AppConfig saved;
        QVERIFY(store.load(saved));
        QVERIFY(saved.replicas.isEmpty());
    }

    void closeWaitsForCaptureAndPreservesThePreShutdownSnapshot()
    {
        QTemporaryDir directory;
        static QSemaphore started;
        static QSemaphore resume;
        auto api = functions();
        api.captureWindow = [](std::uintptr_t, std::int32_t*, std::int32_t*, std::uint8_t**) -> std::int32_t {
            started.release();
            resume.tryAcquire(1, 10000);
            return -2;
        };
        NativeGateway gateway(api);
        MainWindow manager(gateway, directory.path());
        manager.services_.config.keepInTray = false;
        manager.show();
        const auto id = manager.createReplica()->replicaId();
        auto release = qScopeGuard([] { resume.release(); });
        QVERIFY(manager.services_.statistics.requestFrame(id, 123) != 0);
        QVERIFY(started.tryAcquire(1, 3000));
        QVERIFY(!manager.close());
        QVERIFY(manager.shutdown_.waitingForCapture());
        QVERIFY(!manager.close());
        QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
        QVERIFY(!manager.mainTabs_->isEnabled());
        AppConfig saved;
        JsonConfigStore store(directory.path());
        QVERIFY(store.load(saved));
        QCOMPARE(saved.replicas.size(), 1);

        release.dismiss();
        resume.release();
        QTRY_VERIFY(!manager.isVisible());
        QCOMPARE(manager.activeReplicaCount(), std::size_t{0});
        QVERIFY(manager.close());
        AppConfig reopened;
        QVERIFY(store.load(reopened));
        QCOMPARE(reopened.replicas, saved.replicas);
    }

    void closingAfterFailedLoadPreservesTheCorruptConfiguration()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath(QStringLiteral("replicas.json"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray broken("{broken");
        QCOMPARE(file.write(broken), broken.size());
        file.close();
        NativeGateway gateway(functions());
        {
            MainWindow manager(gateway, directory.path());
            static_cast<void>(manager.createReplica());
            int warnings = 0;
            connect(&manager.services_.persistence, &ConfigurationPersistenceCoordinator::writeBlocked,
                &manager, [&] {
                    ++warnings;
                    // Simulate a second close delivered by a modal warning's event loop.
                    QCOMPARE(manager.shutdown_.close(false, [] { QFAIL("Editing disabled twice"); }),
                        ApplicationShutdown::Result::Busy);
                    QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
                });
            QVERIFY(manager.close());
            QCOMPARE(warnings, 1);
            QCOMPARE(manager.activeReplicaCount(), std::size_t{0});
        }
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), broken);
    }

    void closingPreservesCorruptPetSettings()
    {
        QTemporaryDir directory;
        QFile file(directory.filePath(QStringLiteral("desktopPet.json")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray broken("{broken pet");
        QCOMPARE(file.write(broken), broken.size());
        file.close();
        NativeGateway gateway(functions());
        { MainWindow manager(gateway, directory.path()); }
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), broken);
    }

    void mainWindowOwnsOneStatisticsCoordinatorAndOneAudioManager()
    {
        NativeGateway gateway(functions());
        MainWindow window(gateway, freshConfigPath());
        static_cast<void>(window.createReplica());
        static_cast<void>(window.createReplica());
        static_cast<void>(window.createReplica());

        QCOMPARE(window.findChildren<StatisticsCoordinator*>(
                     QStringLiteral("statisticsCoordinator"),
                     Qt::FindDirectChildrenOnly).size(),
                 1);
        QCOMPARE(window.findChildren<AudioFeedbackManager*>(
                     QStringLiteral("audioFeedbackManager"),
                     Qt::FindDirectChildrenOnly).size(),
                 1);
        for (auto* replica : window.replicaWindows()) {
            QVERIFY(replica->findChildren<QMediaPlayer*>(
                QString{}, Qt::FindDirectChildrenOnly).isEmpty());
        }
    }

    void quickFunctionKeysGroupsAutomaticSwitchSettings()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        QCoreApplication::processEvents();

        auto* optionsTitle = manager.findChild<QLabel*>(
            QStringLiteral("softwareOptionsTitle"));
        auto* optionsPanel = manager.findChild<QFrame*>(
            QStringLiteral("softwareOptionsPanel"));
        auto* presetTitle = manager.findChild<QLabel*>(
            QStringLiteral("presetSectionTitle"));
        QVERIFY(optionsTitle != nullptr);
        QVERIFY(optionsPanel != nullptr);
        QVERIFY(presetTitle != nullptr);
        QVERIFY(optionsTitle->geometry().top() < optionsPanel->geometry().top());
        QVERIFY(presetTitle->geometry().bottom() < optionsTitle->geometry().top());

        for (const auto& objectName : {
                 QStringLiteral("raiseReplicaOnClick"),
                 QStringLiteral("restoreWindowsWithGame"),
                 QStringLiteral("keepInTray")}) {
            auto* option = manager.findChild<QCheckBox*>(objectName);
            QVERIFY(option != nullptr);
            QVERIFY(optionsPanel->isAncestorOf(option));
        }

        auto* tabs = manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
        QVERIFY(tabs);
        tabs->setCurrentIndex(6);
        auto* page = tabs->currentWidget();
        auto* toggle = page->findChild<QPushButton*>(QStringLiteral("automaticSwitchToggle"));
        auto* panel = page->findChild<QFrame*>(QStringLiteral("automaticSwitchPanel"));
        QVERIFY(toggle && panel);
        QVERIFY(toggle->text().contains(QStringLiteral("自动切屏")));
        QVERIFY(panel->isVisible());
        for (const auto& name : {QStringLiteral("activateSourceOnColorLogicTrigger"),
                                 QStringLiteral("automaticActivationCooldown"),
                                 QStringLiteral("automaticActivationMouseQuietPeriod"),
                                 QStringLiteral("triggerSwitchKeyValue"),
                                 QStringLiteral("listenTriggerSwitchKey"),
                                 QStringLiteral("triggerSwitchRecentSeconds")}) {
            QVERIFY(!tabs->widget(0)->findChild<QWidget*>(name));
            auto* control = panel->findChild<QWidget*>(name);
            QVERIFY(control && control->isVisible());
        }
        toggle->click();
        QVERIFY(!panel->isVisible());
        toggle->click();
        QVERIFY(panel->isVisible());

        auto* cooldown = panel->findChild<QDoubleSpinBox*>(
            QStringLiteral("automaticActivationCooldown"));
        QVERIFY(cooldown != nullptr);
        QCOMPARE(cooldown->minimum(), 1.0);
        QCOMPARE(cooldown->maximum(), 10.0);
        QCOMPARE(cooldown->singleStep(), 0.5);
        QCOMPARE(cooldown->value(), 5.0);

        auto* window = manager.createReplica();
        QCOMPARE(window->property("automaticActivationCooldownMs").toInt(), 5000);

        cooldown->setValue(7.5);
        QCoreApplication::processEvents();
        QCOMPARE(window->property("automaticActivationCooldownMs").toInt(), 7500);
    }

    void numberInputsIgnoreWheelAndAllowPageScrolling()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.resize(980, 480);
        manager.show();
        QCoreApplication::processEvents();

        auto* tabs = manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
        auto* scroll = manager.findChild<QScrollArea*>(QStringLiteral("quickFunctionKeysPageScroll"));
        QVERIFY(tabs && scroll);
        tabs->setCurrentWidget(scroll);
        scroll->setMaximumHeight(200);
        QCoreApplication::processEvents();
        for (const auto& name : {QStringLiteral("automaticActivationCooldown"),
                                 QStringLiteral("automaticActivationMouseQuietPeriod")}) {
            auto* input = manager.findChild<QDoubleSpinBox*>(name);
            QVERIFY(input && input->isEnabled());
            input->setFocus();
            scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
            scroll->ensureWidgetVisible(input, 0, 0);
            QCoreApplication::processEvents();
            const auto position = input->mapTo(&manager, input->rect().center());
            const auto* target = manager.childAt(position);
            QVERIFY(target == input || (target && input->isAncestorOf(target)));
            const auto previousValue = input->value();
            const auto previousScroll = scroll->verticalScrollBar()->value();
            QVERIFY(previousScroll > 0);
            QTest::wheelEvent(manager.windowHandle(), position, QPoint(0, 120));
            QCOMPARE(input->value(), previousValue);
            QVERIFY(scroll->verticalScrollBar()->value() < previousScroll);
            QTest::keyClick(input, Qt::Key_Up);
            QCOMPARE(input->value(), previousValue + input->singleStep());
        }

        QInputDialog dialog(&manager);
        dialog.setInputMode(QInputDialog::IntInput);
        dialog.setIntRange(0, 20);
        dialog.setIntValue(10);
        dialog.show();
        QCoreApplication::processEvents();
        auto* integer = dialog.findChild<QSpinBox*>();
        QVERIFY(integer);
        QTest::wheelEvent(dialog.windowHandle(), integer->mapTo(&dialog, integer->rect().center()),
                          QPoint(0, 120));
        QCOMPARE(dialog.intValue(), 10);
        QTest::keyClick(integer, Qt::Key_Up);
        QCOMPARE(dialog.intValue(), 11);
    }

    void comboBoxesIgnoreWheelAndAllowPageScrolling()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        QScrollArea scroll(&manager);
        scroll.setWindowFlag(Qt::Dialog);
        scroll.resize(320, 240);
        auto* content = new QWidget;
        content->resize(280, 480);
        auto* combo = new QComboBox(content);
        combo->setGeometry(10, 10, 200, 30);
        combo->addItems({QStringLiteral("Alpha"), QStringLiteral("Bravo"), QStringLiteral("Charlie")});
        scroll.setWidget(content);
        scroll.show();
        QCoreApplication::processEvents();
        QVERIFY(scroll.verticalScrollBar()->maximum() > 0);

        for (const bool editable : {false, true}) {
            combo->setEditable(editable);
            combo->setCurrentIndex(1);
            combo->setFocus();
            scroll.verticalScrollBar()->setValue(0);
            QCoreApplication::processEvents();
            const auto position = combo->mapTo(&scroll, combo->rect().center());
            const auto* target = scroll.childAt(position);
            QVERIFY(target == combo || (target && combo->isAncestorOf(target)));
            QTest::wheelEvent(scroll.windowHandle(), position, QPoint(0, -120));
            QCOMPARE(combo->currentIndex(), 1);
            QVERIFY(scroll.verticalScrollBar()->value() > 0);
            QTest::keyClick(combo, Qt::Key_Down);
            QCOMPARE(combo->currentIndex(), 2);
        }
    }

    void colorTriggerSourceActivationOptionPersistsAndUpdatesReplicas()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.activateSourceOnColorLogicTrigger = false;
        config.automaticActivationCooldownMs = 3000;
        config.automaticActivationMouseQuietPeriodMs = 6000;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        auto* activation = manager.findChild<QCheckBox*>(
            QStringLiteral("activateSourceOnColorLogicTrigger"));
        auto* cooldown = manager.findChild<QDoubleSpinBox*>(
            QStringLiteral("automaticActivationCooldown"));
        QVERIFY(activation != nullptr);
        QVERIFY(cooldown != nullptr);
        QVERIFY(!activation->isChecked());
        QVERIFY(!cooldown->isEnabled());
        auto* quiet = manager.findChild<QDoubleSpinBox*>(QStringLiteral("automaticActivationMouseQuietPeriod"));
        auto* listen = manager.findChild<QPushButton*>(QStringLiteral("listenTriggerSwitchKey"));
        QVERIFY(quiet && listen);
        QVERIFY(!quiet->isEnabled());
        QVERIFY(listen->isEnabled());
        QCOMPARE(cooldown->value(), 3.0);
        QCOMPARE(quiet->value(), 6.0);

        auto* window = manager.createReplica();
        QVERIFY(!window->property("automaticActivationEnabled").toBool());

        activation->setChecked(true);
        QVERIFY(cooldown->isEnabled());
        QVERIFY(quiet->isEnabled());
        cooldown->setValue(7.5);
        quiet->setValue(2.3);
        QVERIFY(window->property("automaticActivationEnabled").toBool());

        AppConfig persisted;
        QVERIFY2(store.load(persisted, &error), qPrintable(error));
        QVERIFY(persisted.activateSourceOnColorLogicTrigger);
        QCOMPARE(persisted.automaticActivationCooldownMs, 7500);
        QCOMPARE(persisted.automaticActivationMouseQuietPeriodMs, 2300);
    }

    void replicaRowOffersIndependentVisibilitySwitch()
    {
        ReplicaRow row(1);
        auto* visibility = row.findChild<QCheckBox*>(QStringLiteral("replicaVisibility"));
        QVERIFY(visibility != nullptr);
        QVERIFY(visibility->isChecked());

        QSignalSpy visibilityChanged(&row, &ReplicaRow::replicaVisibilityChanged);
        visibility->setChecked(false);

        QCOMPARE(visibilityChanged.count(), 1);
        QCOMPARE(visibilityChanged.first().first().toBool(), false);
    }

    void replicaRowOffersDisabledOrAtLeastOneAndAHalfSecondStatisticsIntervals()
    {
        ReplicaRow row(1);
        row.setStyleSheet(appStyleSheet(AppTheme::Black));
        row.show();
        auto* interval = row.findChild<QComboBox*>(QStringLiteral("statisticsInterval"));
        QVERIFY(interval != nullptr);
        auto* status = row.findChild<QLabel*>(QStringLiteral("statisticsStatus"));
        QVERIFY(status && status->isVisible());
        QCOMPARE(status->text(), QStringLiteral("未统计"));
        QVERIFY(!interval->isVisible());
        row.findChild<QPushButton*>(QStringLiteral("replicaDetailsToggle"))->click();
        QVERIFY(interval->isVisible());
        QVERIFY(status->isVisible());
        QCOMPARE(interval->count(), 19);
        QCOMPARE(interval->itemText(0), QStringLiteral("不统计"));
        QCOMPARE(interval->itemData(0).toInt(), 0);
        QCOMPARE(interval->itemText(1), QStringLiteral("1.5 s"));
        QCOMPARE(interval->itemData(1).toInt(), 1500);
        QCOMPARE(interval->findData(500), -1);
        QCOMPARE(interval->findData(1000), -1);
        QCOMPARE(interval->itemText(18), QStringLiteral("10.0 s"));
        QCOMPARE(interval->itemData(18).toInt(), 10000);
        QCOMPARE(interval->currentData().toInt(), 1500);

        QSignalSpy intervalChanged(&row, &ReplicaRow::statisticsIntervalChanged);
        interval->setCurrentIndex(interval->findData(3500));

        QCOMPARE(intervalChanged.count(), 1);
        QCOMPARE(intervalChanged.first().first().toInt(), 3500);
    }

    void hidingReplicaKeepsItsGlobalLogicRunning()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* window = manager.createReplica();
        window->selectSource({123, QStringLiteral("EVE - Alpha")});
        auto* row = manager.replicaRows().first();
        ColorRule rule{1, QStringLiteral("红色"), QStringLiteral("红色"), QStringLiteral(">=2"),
            TriggerFeedback::None, {}, PostTriggerAction::ReverseWait};
        bindGlobalRule(manager, window, rule);
        QVERIFY(!row->findChild<QComboBox*>(QStringLiteral("colorLogicSlotA")));
        QVERIFY(!row->findChild<QCheckBox*>(QStringLiteral("colorLogicEnabled")));
        QVERIFY(row->findChild<QLabel*>(QStringLiteral("colorLogicSummary")));
        QSignalSpy triggered(window, &ReplicaWindow::colorLogicTriggered);
        row->setVisibilityChecked(false);
        QVERIFY(!window->isVisible());
        QVERIFY(window->statisticsIntervalMs() > 0);
        emit window->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
    }

    void frozenPreviewCanReopenWhileBackgroundSampleIsStillBusy()
    {
        QWidget host;
        qint64 now = 0;
        QList<std::function<void()>> tasks;
        int freezes = 0;
        StatisticsCoordinator frames([&] { return now; },
            [](std::uintptr_t, const auto& regions) {
                return QList<std::optional<PixelStatistics>>(regions.size(), PixelStatistics{});
            }, [&](auto task) { tasks.append(std::move(task)); },
            [&](std::uintptr_t) {
                ++freezes;
                QImage image(800, 480, QImage::Format_RGB32);
                image.fill(Qt::blue);
                return image;
            }, nullptr);
        frames.upsert(1, 123, std::nullopt, 1500);
        frames.processDue();
        QCOMPARE(tasks.size(), 1);
        const RegionPreset preset{QStringLiteral("预览"), QRect(20, 30, 100, 80)};
        const auto open = [&] {
            auto* dialog = new DisplayRegionPreview(frames, {{123, QStringLiteral("EVE - Alpha")}}, preset, &host);
            dialog->open();
            return dialog;
        };
        auto* first = open();
        QTest::keyClick(first, Qt::Key_Escape);
        auto* current = open();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto* confirm = current->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        QVERIFY(!confirm->isEnabled());
        QCOMPARE(tasks.size(), 2);
        now = 3500;
        tasks.takeLast()(); // The cancelled preview returns while statistics are still blocked.
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QVERIFY(!confirm->isEnabled());
        QCOMPARE(tasks.size(), 2);
        tasks.takeLast()();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QVERIFY(confirm->isEnabled());
        QCOMPARE(current->monitorRegion(), preset.region);
        QCOMPARE(freezes, 2);
        QCOMPARE(frames.diagnostics().activeBatches, 1);
        current->reject();
        tasks.takeFirst()();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QVERIFY(frames.isIdle());
    }

    void previewAccountSwitchKeepsEditsAndValidatesTheSelectedClient()
    {
        QWidget host;
        auto palette = host.palette();
        palette.setColor(QPalette::Window, Qt::white);
        host.setPalette(palette);
        host.setStyleSheet(appStyleSheet(AppTheme::Black));
        RuntimePolicy policy;
        const QList<WindowInfo> sources{{123, QStringLiteral("EVE - Alpha")},
            {125, QStringLiteral("EVE - Beta")}, {127, QStringLiteral("EVE - Small")},
            {129, QStringLiteral("EVE - Offline")}};
        const auto sizeFor = [](std::uintptr_t hwnd) -> QSize {
            if (hwnd == 123) { return {800, 480}; }
            if (hwnd == 125) { return {330, 180}; }
            if (hwnd == 127) { return {100, 80}; }
            return {};
        };
        StatisticsCoordinator frames([] { return qint64{0}; }, StatisticsCapture{},
            [](auto task) { task(); }, [&](std::uintptr_t hwnd) {
                QImage frame(sizeFor(hwnd), QImage::Format_RGB32);
                if (!frame.isNull()) { frame.fill(hwnd == 123 ? Qt::red : Qt::green); }
                return frame;
            }, nullptr);
        std::uintptr_t validated = 0;
        RegionCaptureController controller(
            {[&] { return sources; }, [](std::uintptr_t) -> std::optional<WindowCaptureGeometry> {
                return std::nullopt; // A frozen preview can be edited without a matching QScreen.
            }, [&](std::uintptr_t hwnd) {
                validated = hwnd;
                return sizeFor(hwnd);
            }}, policy, &host, {}, [](const QString&, int) {}, [] {});
        QSignalSpy saved(&controller, &RegionCaptureController::regionsAccepted);
        const RegionPreset preset{QStringLiteral("示例"), QRect(200, 120, 204, 80)};
        controller.beginDisplayPreview(preset, frames);
        auto* dialog = host.findChild<QDialog*>(QStringLiteral("displayRegionPreview"));
        QVERIFY(dialog);
        auto* accounts = dialog->findChild<QComboBox*>(QStringLiteral("previewAccount"));
        auto* canvas = dialog->findChild<QWidget*>(QStringLiteral("displayRegionCanvas"));
        auto* mode = dialog->findChild<QRadioButton*>(QStringLiteral("editMonitorRegion"));
        auto* confirm = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        QVERIFY(accounts && canvas && mode && confirm);
        QCOMPARE(accounts->count(), 4);
        QCOMPARE(accounts->itemText(0), QStringLiteral("Alpha"));
        QCOMPARE(accounts->itemText(1), QStringLiteral("Beta"));
        canvas->setFixedSize(600, 350);
        accounts->setCurrentIndex(0);
        QTRY_VERIFY(confirm->isEnabled());
        QImage rendered(dialog->size(), QImage::Format_RGB32);
        dialog->render(&rendered);
        QCOMPARE(rendered.pixelColor(1, 1), QColor(QStringLiteral("#0C151D")));
        QVERIFY(accounts->geometry().left() > mode->geometry().right());
        mode->click();
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, QPoint(300, 175));
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, QPoint(320, 185));
        for (int index : {2, 3}) {
            accounts->setCurrentIndex(index);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
            QVERIFY(!confirm->isEnabled());
            QVERIFY(accounts->isEnabled());
        }
        for (int index : {1, 0, 1}) {
            accounts->setCurrentIndex(index);
            QVERIFY(!confirm->isEnabled());
            QTRY_VERIFY(confirm->isEnabled());
            QVERIFY(mode->isChecked());
            QImage painted(canvas->size(), QImage::Format_RGB32);
            canvas->render(&painted);
            QCOMPARE(painted.pixelColor(300, 175), QColor(index ? Qt::green : Qt::red));
        }
        QCOMPARE(saved.count(), 0);
        confirm->click();
        QCOMPARE(validated, std::uintptr_t{125});
        QCOMPARE(saved.count(), 1);
        QCOMPARE(saved.first()[0].value<RegionPreset>(), preset);
        QCOMPARE(saved.first()[1].toRect(), QRect(210, 125, 204, 80));
        QCOMPARE(saved.first()[2].value<QMargins>(), QMargins(10, 5, 0, 0));
    }

    void rapidPreviewSwitchIgnoresOldFramesAndSkipsSupersededAccounts()
    {
        QWidget host;
        QList<std::function<void()>> tasks;
        QList<std::uintptr_t> captured;
        StatisticsCoordinator frames([] { return qint64{0}; }, StatisticsCapture{},
            [&](auto task) { tasks.append(std::move(task)); }, [&](std::uintptr_t hwnd) {
                captured.append(hwnd);
                QImage image(400, 300, QImage::Format_RGB32);
                image.fill(Qt::black);
                return image;
            }, nullptr);
        const QList<WindowInfo> sources{{123, QStringLiteral("EVE - Alpha")},
            {125, QStringLiteral("EVE - Beta")}, {127, QStringLiteral("EVE - Beta")}};
        auto* dialog = new DisplayRegionPreview(frames, sources,
            RegionPreset{QStringLiteral("测试"), QRect(10, 10, 40, 20)}, &host);
        dialog->open();
        auto* accounts = dialog->findChild<QComboBox*>(QStringLiteral("previewAccount"));
        QVERIFY(accounts);
        QVERIFY(accounts->itemText(1) != accounts->itemText(2));
        auto* confirm = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        accounts->setCurrentIndex(1);
        accounts->setCurrentIndex(2);
        QCOMPARE(tasks.size(), 1);
        tasks.takeFirst()();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QVERIFY(!confirm->isEnabled());
        QCOMPARE(tasks.size(), 1);
        tasks.takeFirst()();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QVERIFY(confirm->isEnabled());
        QCOMPARE(dialog->sourceWindow(), std::uintptr_t{127});
        QCOMPARE(captured, QList<std::uintptr_t>({123, 127}));
        dialog->reject();
    }

    void frozenPreviewEditsBothRegionsAfterZoomAndPan()
    {
        QWidget host;
        RuntimePolicy policy;
        WindowCaptureGeometry geometry{QRect(0, 0, 800, 480), QRectF(0, 0, 800, 480),
                                       QRect(0, 0, 800, 480), QStringLiteral("display")};
        int captures = 0;
        QImage source(800, 480, QImage::Format_RGB32);
        source.fill(QColor(38, 73, 102));
        StatisticsCoordinator frames([] { return qint64{0}; }, StatisticsCapture{},
            [](std::function<void()> work) { work(); },
            [&](std::uintptr_t hwnd) {
                ++captures;
                return hwnd == 123 ? source : QImage{};
            }, nullptr);
        frames.start();
        QString message;
        RegionCaptureController controller(
            {[] { return QList<WindowInfo>{{123, QStringLiteral("EVE - Alpha")}}; },
             {}, [&](std::uintptr_t) { return geometry.nativeClientBounds.size(); }},
            policy, &host, {}, [&](const QString& text, int) { message = text; }, [] {});
        AppConfig config;
        const QRect monitor(200, 120, 204, 80);
        config.regionPresets = {{QStringLiteral("速度"), monitor}};
        RegionPresetController presets(config.regionPresets,
            [&](int row, const QString& name) { return renameRegionPreset(config, row, name); }, &host);
        connect(&controller, &RegionCaptureController::regionsAccepted,
                &presets, &RegionPresetController::updateRegions);
        QSignalSpy saved(&presets, &RegionPresetController::persistRequested);
        const auto open = [&]() {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            controller.beginDisplayPreview(config.regionPresets.first(), frames);
            return host.findChild<QDialog*>(QStringLiteral("displayRegionPreview"));
        };
        auto* dialog = open();
        QVERIFY(dialog);
        auto* canvas = dialog->findChild<QWidget*>(QStringLiteral("displayRegionCanvas"));
        QVERIFY(canvas);
        canvas->setFixedSize(600, 350);
        auto* buttons = dialog->findChild<QDialogButtonBox*>();
        QVERIFY(buttons);
        QTRY_VERIFY(buttons->button(QDialogButtonBox::Ok)->isEnabled());
        source.fill(Qt::red);
        QImage painted(canvas->size(), QImage::Format_RGB32);
        canvas->render(&painted);
        QCOMPARE(painted.pixelColor(300, 175), QColor(38, 73, 102));
        bool blue = false, orange = false;
        for (int y = 110; y < 150; ++y) {
            for (int x = 88; x < 100; ++x) {
                const auto color = painted.pixelColor(x, y);
                blue |= color.blue() > 200 && color.red() < 80;
                orange |= color.red() > 200 && color.blue() < 100;
            }
        }
        QVERIFY(blue && orange);

        // The initial display spans 408 logical pixels. One wheel step scales it to 510.
        const QPoint center(300, 175);
        QWheelEvent zoom(center, canvas->mapToGlobal(center), {}, QPoint(0, 120),
                         Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(canvas, &zoom);
        const auto drag = [canvas](QPoint from, QPoint to) {
            QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, from);
            QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, to);
        };
        drag(center, center + QPoint(25, 10));
        drag({67, 185}, {17, 185});
        drag({583, 288}, {593, 313});
        auto* editMonitor = dialog->findChild<QRadioButton*>(QStringLiteral("editMonitorRegion"));
        QVERIFY(editMonitor);
        editMonitor->click();
        // Shrink from the top left, then move beyond the top and right of the display.
        drag({70, 85}, {95, 110});
        drag(center, center + QPoint(25, -50));
        geometry.nativeClientBounds.translate(40, 20);
        QSignalSpy confirmed(dialog, &QDialog::accepted);
        QTest::keyClick(dialog, Qt::Key_Return);
        QCOMPARE(confirmed.size(), 1);
        QCOMPARE(saved.size(), 1);
        QCOMPARE(config.regionPresets.first().region, QRect(220, 110, 194, 70));
        QCOMPARE(config.regionPresets.first().displayMargins, QMargins(40, 0, 0, 30));
        QCOMPARE(captures, 1);

        dialog = open();
        QVERIFY(dialog);
        auto* secondCanvas = dialog->findChild<QWidget*>(QStringLiteral("displayRegionCanvas"));
        QVERIFY(secondCanvas);
        secondCanvas->setFixedSize(600, 350);
        auto* secondMonitor = dialog->findChild<QRadioButton*>(QStringLiteral("editMonitorRegion"));
        QVERIFY(secondMonitor);
        QTRY_VERIFY(secondMonitor->isEnabled());
        secondMonitor->click();
        QTest::mousePress(secondCanvas, Qt::LeftButton, Qt::NoModifier, center);
        QTest::mouseRelease(secondCanvas, Qt::LeftButton, Qt::NoModifier, center + QPoint(20, 10));
        QTest::keyClick(dialog, Qt::Key_Escape);
        QCOMPARE(saved.size(), 1);
        QCOMPARE(config.regionPresets.first().region, QRect(220, 110, 194, 70));
        dialog = open();
        QVERIFY(dialog);
        QTRY_VERIFY(dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled());
        geometry.nativeClientBounds.setWidth(799);
        QTest::keyClick(dialog, Qt::Key_Return);
        QVERIFY(message.contains(QStringLiteral("画面已变化")));
        QCOMPARE(saved.size(), 1);
        QCOMPARE(config.regionPresets.first().displayMargins, QMargins(40, 0, 0, 30));

        // The bottom edges of both boxes are clipped on this client. Editing the left
        // edge must preserve the full stored height and the hidden bottom margin.
        geometry.nativeClientBounds.setWidth(800);
        auto& clipped = config.regionPresets.first();
        clipped.region = QRect(200, 400, 204, 160);
        clipped.displayMargins = QMargins(0, 0, 0, 40);
        dialog = open();
        QVERIFY(dialog);
        auto* clippedCanvas = dialog->findChild<QWidget*>(QStringLiteral("displayRegionCanvas"));
        QVERIFY(clippedCanvas);
        clippedCanvas->setFixedSize(600, 350);
        auto* mode = dialog->findChild<QRadioButton*>(QStringLiteral("editMonitorRegion"));
        QVERIFY(mode);
        QTRY_VERIFY(mode->isEnabled());
        mode->click();
        QTest::mousePress(clippedCanvas, Qt::LeftButton, Qt::NoModifier, QPoint(96, 175));
        QTest::mouseRelease(clippedCanvas, Qt::LeftButton, Qt::NoModifier, QPoint(116, 175));
        QTest::keyClick(dialog, Qt::Key_Return);
        QCOMPARE(saved.size(), 2);
        QCOMPARE(clipped.region, QRect(210, 400, 194, 160));
        QCOMPARE(clipped.displayMargins, QMargins(10, 0, 0, 40));
    }

    void screenRegionCaptureRejectsMovedReplicaSource()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* replica = manager.createReplica();
        QVERIFY(replica);
        replica->selectSource({123, QStringLiteral("EVE - Alpha")});
        QVERIFY(!replica->sourceFrameSize().isEmpty());

        RuntimePolicy policy;
        QWidget host;
        WindowCaptureGeometry geometry{
            QRect(0, 0, 200, 160), QRectF(10, 10, 100, 60),
            QRect(20, 20, 200, 120), QStringLiteral("display")};
        QString message;
        RegionCaptureController controller(
            {{}, [&](std::uintptr_t) { return std::optional{geometry}; }},
            policy, &host,
            [replica](ReplicaId) { return replica; },
            [&](const QString& text, int) { message = text; }, [] {});
        QSignalSpy captured(replica, &ReplicaWindow::regionCaptured);

        controller.beginScreenRegionCapture(replica->replicaId());
        QPointer<ScreenRegionCaptureOverlay> previous = host.findChild<ScreenRegionCaptureOverlay*>();
        QVERIFY(previous && policy.regionCapture);
        QTest::keyClick(previous.data(), Qt::Key_Escape);
        QVERIFY(!policy.regionCapture);
        controller.beginScreenRegionCapture(replica->replicaId());
        QCoreApplication::sendPostedEvents(previous.data(), QEvent::DeferredDelete);
        QVERIFY(!previous);
        auto* overlay = host.findChild<ScreenRegionCaptureOverlay*>();
        QVERIFY(overlay && overlay->isVisible());
        QVERIFY(policy.regionCapture);
        geometry.nativeClientBounds.translate(12, 0);
        QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(20, 25));
        QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(29, 34));
        QTest::keyClick(overlay, Qt::Key_Return);
        QCOMPARE(captured.size(), 0);
        QCOMPARE(message, QStringLiteral("游戏窗口位置或尺寸已变化，已取消本次框选"));
        QVERIFY(!policy.regionCapture);
    }

    void replicaRowEnablesPresetSaveOnlyAfterRegionCapture()
    {
        ReplicaRow row(3);
        auto* save = row.findChild<QPushButton*>(QStringLiteral("saveRegionPreset"));
        QVERIFY(save != nullptr);
        QVERIFY(!save->isEnabled());

        QSignalSpy requested(&row, &ReplicaRow::saveRegionPresetRequested);
        row.setCaptureRegion(QStringLiteral("300×180 @ (10,20)"));
        QVERIFY(save->isEnabled());
        QTest::mouseClick(save, Qt::LeftButton);
        QCOMPARE(requested.count(), 1);

        row.setCaptureRegion(QStringLiteral("未截取"));
        QVERIFY(!save->isEnabled());
    }

    void replicaRowShowsResetMessageWithoutEnablingPresetSave()
    {
        ReplicaRow row(1);
        auto* save = row.findChild<QPushButton*>(QStringLiteral("saveRegionPreset"));
        QVERIFY(save != nullptr);
        row.setCaptureRegion(QStringLiteral("未发现区域，已重置"));
        QVERIFY(!save->isEnabled());
        auto* regionEdit = row.findChild<QLineEdit*>(QStringLiteral("capturedRegion"));
        QVERIFY(regionEdit != nullptr);
        QCOMPARE(regionEdit->text(), QStringLiteral("未发现区域，已重置"));
    }

    void replicaRowRegionInputParsesAndEmitsRect()
    {
        ReplicaRow row(1);
        auto* regionEdit = row.findChild<QLineEdit*>(QStringLiteral("capturedRegion"));
        QVERIFY(regionEdit != nullptr);
        QSignalSpy edited(&row, &ReplicaRow::regionEditRequested);

        regionEdit->setText(QStringLiteral("231,236,488,366"));
        QTest::keyClick(regionEdit, Qt::Key_Return);
        QCOMPARE(edited.count(), 1);
        QCOMPARE(edited.first().first().toRect(), QRect(231, 236, 488, 366));

        regionEdit->setText(QStringLiteral("488×366 @ (231,236)"));
        QTest::keyClick(regionEdit, Qt::Key_Return);
        QCOMPARE(edited.count(), 2);
        QCOMPARE(edited.last().first().toRect(), QRect(231, 236, 488, 366));

        regionEdit->setText(QStringLiteral("abc"));
        QTest::keyClick(regionEdit, Qt::Key_Return);
        QCOMPARE(edited.count(), 2);
        QCOMPARE(regionEdit->text(), QStringLiteral("未截取"));
    }

    void replicaRowDisplaysPixelStatisticsAndUnavailableState()
    {
        ReplicaRow row(2);
        row.setStatisticsColors(defaultPixelColorTargets());
        row.show();
        auto* red = row.findChild<QLabel*>(QStringLiteral("redPixelPercentage"));
        auto* white = row.findChild<QLabel*>(QStringLiteral("whitePixelPercentage"));
        QVERIFY(red != nullptr);
        QVERIFY(white != nullptr);
        QCOMPARE(red->text(), QStringLiteral("红色像素：--"));
        QCOMPARE(white->text(), QStringLiteral("白色像素：--"));

        row.setPixelStatistics(12, 5);
        QCOMPARE(red->text(), QStringLiteral("红色像素：12"));
        QCOMPARE(white->text(), QStringLiteral("白色像素：5"));

        row.clearPixelStatistics();
        QCOMPARE(red->text(), QStringLiteral("红色像素：--"));
        QCOMPARE(white->text(), QStringLiteral("白色像素：--"));
    }

    void hiddenStatisticsPageDefersLabelsAndShowsOnlyTheLatestResult()
    {
        QStackedWidget pages;
        auto* row = new ReplicaRow(1);
        row->setStatisticsColors(defaultPixelColorTargets());
        pages.addWidget(row);
        pages.addWidget(new QWidget);
        pages.show();
        auto* red = row->findChild<QLabel*>(QStringLiteral("redPixelPercentage"));
        QVERIFY(red);
        QVERIFY(red->isVisible());
        row->setPixelStatistics(10, 5);
        QCOMPARE(red->text(), QStringLiteral("红色像素：10"));

        pages.setCurrentIndex(1);
        QVERIFY(!red->isVisible());
        for (int count = 11; count <= 40; ++count) { row->setPixelStatistics(count, 5); }
        QCOMPARE(red->text(), QStringLiteral("红色像素：10"));
        pages.setCurrentIndex(0);
        QCOMPARE(red->text(), QStringLiteral("红色像素：40"));
        row->setPixelStatistics(40, 5);
        QCOMPARE(red->text(), QStringLiteral("红色像素：40"));

        pages.setCurrentIndex(1);
        row->setPixelStatistics(99, 5);
        row->clearPixelStatistics();
        QCOMPARE(red->text(), QStringLiteral("红色像素：40"));
        pages.setCurrentIndex(0);
        QCOMPARE(red->text(), QStringLiteral("红色像素：--"));
    }

    void collapsedStatisticsResumeWithLatestResultAndUnavailableState()
    {
        ReplicaRow row(1);
        row.setStatisticsColors(defaultPixelColorTargets());
        row.show();
        auto* red = row.findChild<QLabel*>(QStringLiteral("redPixelPercentage"));
        QVERIFY(red);
        auto* summary = row.findChild<QLabel*>(QStringLiteral("collapsedPixelStatistics"));
        QVERIFY(summary);
        QVERIFY(!summary->isVisible());
        row.setPixelStatistics(1, 2);
        row.setCollapsed(true);
        auto* status = row.findChild<QLabel*>(QStringLiteral("collapsedStatisticsStatus"));
        QVERIFY(status && status->isVisible());
        QCOMPARE(status->text(), QStringLiteral("未统计"));
        row.setSamplingActive(true);
        QCOMPARE(status->text(), QStringLiteral("统计中"));
        QVERIFY(!red->isVisible());
        QVERIFY(summary->isVisible());
        QCOMPARE(summary->text(), QStringLiteral("红色像素：1    白色像素：2    蓝色像素：0"));
        row.setColorStatistics(PixelStatistics{30, 8, 9, 13});
        QCOMPARE(summary->text(), QStringLiteral("红色像素：8    白色像素：9    蓝色像素：13"));
        QCOMPARE(red->text(), QStringLiteral("红色像素：1"));
        row.hide();
        row.setColorStatistics(PixelStatistics{40, 10, 12, 18});
        QCOMPARE(summary->text(), QStringLiteral("红色像素：8    白色像素：9    蓝色像素：13"));
        row.show();
        QCOMPARE(summary->text(), QStringLiteral("红色像素：10    白色像素：12    蓝色像素：18"));
        row.setCollapsed(false);
        QVERIFY(!summary->isVisible());
        QVERIFY(!status->isVisible());
        QCOMPARE(red->text(), QStringLiteral("红色像素：10"));
        row.setCollapsed(true);
        row.clearPixelStatistics();
        QCOMPARE(summary->text(), QStringLiteral("红色像素：--    白色像素：--    蓝色像素：--"));
        row.setCollapsed(false);
        QCOMPARE(red->text(), QStringLiteral("红色像素：--"));
    }

    void replicaCountsFollowActiveConditionsAcrossSwitchesAndGroupedRows()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* a = manager.createReplica();
        auto* b = manager.createReplica();
        const WindowInfo source{123, QStringLiteral("EVE Online - Alpha")};
        a->selectSource(source);
        b->selectSource(source);
        manager.show();
        auto* tabs = manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
        QVERIFY(tabs);
        tabs->setCurrentIndex(1);
        auto* row = manager.replicaRows().first();
        auto* summary = row->findChild<QLabel*>(QStringLiteral("collapsedPixelStatistics"));
        QVERIFY(summary);
        row->setCollapsed(true);
        QVERIFY(summary->isVisible());
        QVERIFY(summary->text().isEmpty());

        ColorRule red;
        red.number = 1;
        red.targetReplicaId = "A";
        red.windowConditions = {{QStringLiteral("红色"), ">999", -1, "A"},
                                {QStringLiteral("#12AB56"), ">999", 8, "B"}};
        auto next = red;
        next.number = 2;
        next.enabled = false;
        next.windowConditions = {{QStringLiteral("#12ab56"), ">999", 16, "A"}};
        auto duplicate = red;
        duplicate.number = 3;
        duplicate.windowConditions.removeFirst();
        auto* runtime = manager.findChild<WindowColorLogicRuntime*>();
        QVERIFY(runtime);
        runtime->configure({red, next, duplicate}, {{"A", {1, 2}}});
        runtime->attach("A", a->colorLogicTarget());
        runtime->attach("B", b->colorLogicTarget());
        PixelStatistics sample{100, 0, 42, 5};
        sample.colors = {{{QStringLiteral("#12ab56"), 8}, 7}, {{QStringLiteral("#12ab56"), 16}, 19}};
        emit a->colorStatisticsChanged(sample);
        emit b->colorStatisticsChanged(sample);
        QCOMPARE(summary->text().count(QStringLiteral("像素")), 2);
        QVERIFY(summary->text().contains(QStringLiteral("红色像素：0")));
        QVERIFY(summary->text().contains(QStringLiteral("绿色*像素：7")));
        QVERIFY(summary->toolTip().contains(QStringLiteral("#12ab56")));
        QCOMPARE(summary->text().count(QLatin1Char('\n')), 1);

        // Switching readers keeps the sample when the background targets are unchanged.
        emit a->sharedLogicToggleRequested();
        QVERIFY(!summary->text().contains(QStringLiteral("红色")));
        QVERIFY(summary->text().contains(QStringLiteral("绿色*像素：19")));
        emit b->pixelStatisticsUnavailable();
        QVERIFY(summary->text().contains(QStringLiteral("绿色*像素：--")));
        row->setCollapsed(false);
        QVERIFY(!row->findChild<QLabel*>(QStringLiteral("redPixelPercentage")));
        auto* custom = row->findChild<QLabel*>(QStringLiteral("customPixelCount0"));
        QVERIFY(custom && custom->isVisible());
        QCOMPARE(custom->text(), QStringLiteral("绿色*像素：19"));
        row->setCollapsed(true);
        runtime->configure({});
        QVERIFY(summary->text().isEmpty());
        QVERIFY(summary->toolTip().isEmpty());
        manager.close();
    }

    void customPixelNamesDistinguishPresetsAndSimilarShades()
    {
        ReplicaRow row(1);
        const QList<PixelColorTarget> targets{
            {QStringLiteral("红色"), 12}, {QStringLiteral("#ff0000"), 0},
            {QStringLiteral("#12ab56"), 8}, {QStringLiteral("#00ff00"), 16},
            {QStringLiteral("#ffffff"), 0}, {QStringLiteral("#888888"), 0},
            {QStringLiteral("#000000"), 0}};
        row.setStatisticsColors(targets);
        PixelStatistics sample;
        for (qsizetype i = 0; i < targets.size(); ++i) { sample.colors.append({targets[i], i}); }
        row.setColorStatistics(sample);
        row.show();
        auto* preset = row.findChild<QLabel*>(QStringLiteral("redPixelPercentage"));
        auto* custom = row.findChild<QLabel*>(QStringLiteral("customPixelCount1"));
        QVERIFY(preset && custom);
        QCOMPARE(preset->text(), QStringLiteral("红色像素：0"));
        QCOMPARE(custom->text(), QStringLiteral("红色*像素：1"));
        QVERIFY(custom->toolTip().contains(QStringLiteral("#ff0000")));
        row.setCollapsed(true);
        auto* summary = row.findChild<QLabel*>(QStringLiteral("collapsedPixelStatistics"));
        QVERIFY(summary);
        QCOMPARE(summary->text(), QStringLiteral(
            "红色像素：0    红色*像素：1    绿色*1像素：2    绿色*2像素：3    "
            "白色*像素：4    灰色*像素：5    黑色*像素：6"));
        QVERIFY(summary->toolTip().contains(QStringLiteral("绿色*1（自定义）  #12ab56  RGB 每通道容差 8")));
        QVERIFY(summary->toolTip().contains(QStringLiteral("绿色*2（自定义）  #00ff00  RGB 每通道容差 16")));
        row.setStatisticsColors({targets[2]});
        QCOMPARE(summary->text(), QStringLiteral("绿色*像素：2"));
        QVERIFY(!summary->toolTip().contains(QStringLiteral("#00ff00")));
    }

    void collapsedStatisticsUseConfiguredColorTolerances()
    {
        ReplicaRow row(1);
        const QList<PixelColorTarget> targets{
            {QStringLiteral("红色"), 12},
            {QStringLiteral("白色"), 24},
            {QStringLiteral("蓝色"), 36},
            {QStringLiteral("#123456"), 8}};
        row.setStatisticsColors(targets);
        row.show();
        auto* summary = row.findChild<QLabel*>(QStringLiteral("collapsedPixelStatistics"));
        QVERIFY(summary);
        // Default counters are zero; configured targets have their own counts.
        PixelStatistics statistics;
        for (qsizetype index = 0; index < targets.size(); ++index) {
            statistics.colors.append({targets[index], index + 1});
        }
        row.setColorStatistics(statistics);
        const auto expandedText = [&row] {
            return QStringList{
                row.findChild<QLabel*>(QStringLiteral("redPixelPercentage"))->text(),
                row.findChild<QLabel*>(QStringLiteral("whitePixelPercentage"))->text(),
                row.findChild<QLabel*>(QStringLiteral("bluePixelPercentage"))->text(),
                row.findChild<QLabel*>(QStringLiteral("customPixelCount3"))->text()
            }.join(QStringLiteral("    "));
        };
        const QString expected = QStringLiteral(
            "红色像素：1    白色像素：2    蓝色像素：3    蓝色*像素：4");
        QCOMPARE(expandedText(), expected);
        row.setCollapsed(true);
        QCOMPARE(summary->text(), expected);
        statistics.colors[0].count = 9;
        row.setColorStatistics(statistics);
        QVERIFY(summary->text().startsWith(QStringLiteral("红色像素：9")));
        row.setCollapsed(false);
        QCOMPARE(expandedText(), summary->text());
        row.setCollapsed(true);
        row.clearPixelStatistics();
        QCOMPARE(summary->text(), QStringLiteral(
            "红色像素：--    白色像素：--    蓝色像素：--    蓝色*像素：--"));
    }

    void changingHiddenStatisticsColorsInvalidatesOldDisplayCache()
    {
        ReplicaRow row(1);
        row.setStatisticsColors(defaultPixelColorTargets());
        row.show();
        row.setPixelStatistics(12, 3);
        row.hide();
        const PixelColorTarget target{QStringLiteral("#123456"), 0};
        row.setStatisticsColors({target});
        auto* custom = row.findChild<QLabel*>(QStringLiteral("customPixelCount0"));
        QVERIFY(custom);
        QImage image(2, 1, QImage::Format_RGB32);
        image.fill(QColor(target.color));
        row.setColorStatistics(calculatePixelStatistics(image, std::nullopt, {target}));
        QCOMPARE(custom->text(), QStringLiteral("蓝色*像素：--"));
        row.show();
        QCOMPARE(custom->text(), QStringLiteral("蓝色*像素：2"));
        row.hide();
        row.clearPixelStatistics();
        row.setStatisticsColors(defaultPixelColorTargets());
        row.show();
        QCOMPARE(row.findChild<QLabel*>(QStringLiteral("redPixelPercentage"))->text(),
                 QStringLiteral("红色像素：--"));
    }

    void buttonCreatesIndependentReplicasAndRows()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        auto* button = manager.findChild<QPushButton*>(QStringLiteral("createButton"));
        QVERIFY(button != nullptr);

        QTest::mouseClick(button, Qt::LeftButton);
        QTest::mouseClick(button, Qt::LeftButton);
        QTest::mouseClick(button, Qt::LeftButton);
        QCoreApplication::processEvents();

        QCOMPARE(manager.activeReplicaCount(), std::size_t{3});
        QCOMPARE(manager.replicaRows().size(), 3);
        QCOMPARE(manager.replicaWindows().size(), 3);
        QCOMPARE(manager.countLabel()->text(), QStringLiteral("3 个小窗"));
        for (auto* window : manager.replicaWindows()) {
            QVERIFY(window->isWindow());
            QVERIFY(window->isVisible());
        }
    }

    void hideCurrentReplicasRespectsFiltersAndConfirmation_data()
    {
        QTest::addColumn<bool>("filterSource");
        QTest::addColumn<bool>("filterRegion");
        QTest::addColumn<bool>("confirm");
        QTest::newRow("cancel") << true << true << false;
        QTest::newRow("source-and-region") << true << true << true;
        QTest::newRow("source-only") << true << false << true;
        QTest::newRow("region-only") << false << true << true;
        QTest::newRow("all") << false << false << true;
    }

    void hideCurrentReplicasRespectsFiltersAndConfirmation()
    {
        QFETCH(bool, filterSource);
        QFETCH(bool, filterRegion);
        QFETCH(bool, confirm);
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        QList<ReplicaWindow*> windows;
        for (int i = 0; i < 4; ++i) {
            windows.append(manager.createReplica());
        }
        const auto rows = manager.replicaRows();
        for (int i = 0; i < rows.size(); ++i) {
            windows[i]->selectSource(i == 3 ? WindowInfo{456, "EVE Online - Beta"}
                                          : WindowInfo{123, "EVE Online - Alpha"});
            rows[i]->setRegionPresets({{"Target", QRect(0, 0, 20, 20)},
                                      {"Other", QRect(30, 0, 20, 20)}});
            rows[i]->setCurrentRegionPresetName(i == 2 ? "Other" : "Target");
        }
        auto* source = manager.findChild<QComboBox*>(QStringLiteral("replicaSourceFilter"));
        auto* region = manager.findChild<QComboBox*>(QStringLiteral("replicaRegionFilter"));
        auto* hide = manager.findChild<QPushButton*>(QStringLiteral("hideCurrentReplicas"));
        auto* collapse = manager.findChild<QPushButton*>(QStringLiteral("collapseAllReplicas"));
        QVERIFY(source && region && hide && collapse);
        if (filterSource) {
            const int index = source->findData(QStringLiteral("Alpha"));
            QVERIFY(index > 0);
            source->setCurrentIndex(index);
        }
        if (filterRegion) {
            const int index = region->findData(QStringLiteral("Target"));
            QVERIFY(index > 0);
            region->setCurrentIndex(index);
        }
        collapse->click();
        hide->click();
        auto* confirmation = manager.findChild<QMessageBox*>();
        QVERIFY(confirmation);
        for (auto* window : windows) { QVERIFY(window->isVisible()); }
        confirmation->button(confirm ? QMessageBox::Yes : QMessageBox::No)->click();
        QCoreApplication::processEvents();
        for (int i = 0; i < windows.size(); ++i) {
            const bool hidden = confirm && (!filterSource || i != 3) && (!filterRegion || i != 2);
            QCOMPARE(windows[i]->isVisible(), !hidden);
            QCOMPARE(rows[i]->visibilityChecked(), !hidden);
        }
        QCOMPARE(manager.activeReplicaCount(), std::size_t{4});
    }

    void optimizeReplicaLayoutAlignsVisibleWindowsAndPersistsPositions()
    {
        const auto restoreSources = qScopeGuard([count = mockWindowCount, a = mockWindows[0], b = mockWindows[1]] {
            mockWindowCount = count;
            mockWindows[0] = a;
            mockWindows[1] = b;
        });
        setMockWindow(0, 123, L"EVE - Alpha");
        setMockWindow(1, 456, L"EVE - Beta");
        mockWindowCount = 2;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        manager.show();
        auto* left = manager.createReplica();
        auto* right = manager.createReplica();
        auto* hidden = manager.createReplica();
        const QSize size(180, 120);
        for (auto* window : {left, right, hidden}) {
            window->selectSource(window == left ? WindowInfo{123, QStringLiteral("EVE - Alpha")}
                                               : WindowInfo{456, QStringLiteral("EVE - Beta")});
            window->setCapturedRegion(QRect(QPoint(0, 0), size));
            window->resize(size);
        }
        left->move(100, 100);
        right->move(270, 106);
        hidden->move(185, 103);
        auto* visibility = manager.replicaRows().last()->findChild<QCheckBox*>(QStringLiteral("replicaVisibility"));
        QVERIFY(visibility);
        visibility->setChecked(false);
        QCoreApplication::processEvents();
        QVERIFY(left->geometry().intersects(right->geometry()));
        QVERIFY(!hidden->isVisible());
        const QRect initialLeft = left->geometry();
        const QRect initialRight = right->geometry();
        const QRect hiddenGeometry = hidden->geometry();

        auto* optimize = manager.findChild<QPushButton*>(QStringLiteral("optimizeReplicaLayout"));
        QVERIFY(optimize);
        QCOMPARE(optimize->text(), QStringLiteral("优化小窗布局"));
        optimize->click();
        QTRY_VERIFY(visibleLayoutPreview());
        QCOMPARE(left->geometry(), initialLeft);
        QCOMPARE(right->geometry(), initialRight);
        QTest::keyClick(visibleLayoutPreview(), Qt::Key_Escape);
        QTRY_VERIFY(!visibleLayoutPreview());
        QCOMPARE(left->geometry(), initialLeft);
        QCOMPARE(right->geometry(), initialRight);
        QCOMPARE(hidden->geometry(), hiddenGeometry);

        optimize->click();
        QTRY_VERIFY(visibleLayoutPreview());
        QTest::keyClick(visibleLayoutPreview(), Qt::Key_Return);
        QTRY_VERIFY(!visibleLayoutPreview());
        QCoreApplication::processEvents();
        QVERIFY(left->isVisible() && right->isVisible());
        QCOMPARE(left->size(), size);
        QCOMPARE(right->size(), size);
        QCOMPARE(left->y(), right->y());
        QVERIFY(left->geometry().right() < right->geometry().left());
        QCOMPARE(hidden->geometry(), hiddenGeometry);
        QVERIFY(!hidden->isVisible());

        JsonConfigStore store(directory.path());
        AppConfig saved;
        QString error;
        QTRY_VERIFY2(store.load(saved, &error) && saved.replicas.size() == 3
                         && saved.replicas[0].position == left->pos()
                         && saved.replicas[1].position == right->pos(),
                     qPrintable(error));
        QCOMPARE(saved.replicas[2].position, hidden->pos());
        QVERIFY(!saved.replicas[2].visible);

        const QRect leftGeometry = left->geometry();
        const QRect rightGeometry = right->geometry();
        optimize->click();
        QTRY_VERIFY(visibleLayoutPreview());
        QTest::keyClick(visibleLayoutPreview(), Qt::Key_Return);
        QTRY_VERIFY(!visibleLayoutPreview());
        QCOMPARE(left->geometry(), leftGeometry);
        QCOMPARE(right->geometry(), rightGeometry);
        QCOMPARE(hidden->geometry(), hiddenGeometry);
        QVERIFY(!hidden->isVisible());
    }

    void layoutPreviewDragsAndScalesTouchingWindowsAsOneGroup()
    {
        const auto restoreSources = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockWindowCount = count;
            mockWindows[0] = source;
        });
        setMockWindow(0, 123, L"EVE - Alpha");
        mockWindowCount = 1;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        manager.show();
        auto* screen = manager.screen();
        const QPoint origin = screen->availableGeometry().topLeft() + QPoint(100, 140);
        const QRect leftRect(origin, QSize(120, 80));
        const QRect rightRect = leftRect.translated(leftRect.width(), 0);
        auto* left = manager.createReplica();
        auto* right = manager.createReplica();
        for (auto* window : {left, right}) {
            window->selectSource({123, QStringLiteral("EVE - Alpha")});
            window->setCapturedRegion(QRect(10, 20, 240, 160));
            window->setGeometry(window == left ? leftRect : rightRect);
        }
        auto* optimize = manager.findChild<QPushButton*>(QStringLiteral("optimizeReplicaLayout"));
        QVERIFY(optimize);
        const QPoint shift(40, 32);
        const QRect group = leftRect.united(rightRect);
        for (bool apply : {false, true}) {
            optimize->click();
            QTRY_VERIFY(visibleLayoutPreview(screen));
            auto* preview = visibleLayoutPreview(screen);
            QTRY_COMPARE(preview->geometry(), screen->geometry());
            const auto drag = [preview](QPoint start, QPoint delta) {
                const QPoint from = preview->mapFromGlobal(start);
                auto* handle = preview->windowHandle();
                QTest::mousePress(handle, Qt::LeftButton, Qt::NoModifier, from);
                QTest::mouseMove(handle, from + delta);
                QTest::mouseRelease(handle, Qt::LeftButton, Qt::NoModifier, from + delta);
            };
            drag(leftRect.center(), shift);
            drag(group.bottomRight() + shift, QPoint(120, 40));
            QCOMPARE(left->geometry(), leftRect);
            QCOMPARE(right->geometry(), rightRect);
            QTest::keyClick(preview, apply ? Qt::Key_Return : Qt::Key_Escape);
            QTRY_VERIFY(!visibleLayoutPreview());
            if (!apply) {
                QCOMPARE(left->geometry(), leftRect);
                QCOMPARE(right->geometry(), rightRect);
            }
        }

        const QRect expectedLeft(origin + shift, QSize(180, 120));
        const QRect expectedRight = expectedLeft.translated(expectedLeft.width(), 0);
        QCOMPARE(left->geometry(), expectedLeft);
        QCOMPARE(right->geometry(), expectedRight);
        JsonConfigStore store(directory.path());
        AppConfig saved;
        QString error;
        QTRY_VERIFY2(store.load(saved, &error) && saved.replicas.size() == 2
                         && QRect(saved.replicas[0].position, saved.replicas[0].size) == expectedLeft
                         && QRect(saved.replicas[1].position, saved.replicas[1].size) == expectedRight,
                     qPrintable(error));
    }

    void layoutPreviewColorsMatchAppliedRegionsAndStalePreviewsAreDiscarded()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        auto* screen = manager.screen();
        const auto origin = screen->availableGeometry().topLeft();
        const QList<QPoint> offsets{{70, 70}, {180, 76}, {380, 65}, {386, 145}};
        const QRect region(0, 0, 120, 80);
        const QList<RegionPreset> presets{{"Local", region}, {"Waves", region}};
        QList<ReplicaWindow*> windows;
        for (int i = 0; i < offsets.size(); ++i) {
            auto* window = manager.createReplica();
            window->setCapturedRegion(region);
            window->resize(region.size());
            window->move(origin + offsets[i]);
            auto* row = manager.replicaRows().last();
            row->setRegionPresets(presets);
            row->setCurrentRegionPresetName(i < 2 ? "Local" : "Waves");
            windows.append(window);
        }
        ReplicaWindow* secondaryWindow = nullptr;
        QScreen* secondaryScreen = nullptr;
        for (auto* candidate : QGuiApplication::screens()) {
            if (candidate == screen) { continue; }
            secondaryScreen = candidate;
            secondaryWindow = manager.createReplica();
            secondaryWindow->resize(region.size());
            secondaryWindow->move(candidate->availableGeometry().topLeft() + QPoint(80, 80));
            break;
        }
        auto* optimize = manager.findChild<QPushButton*>(QStringLiteral("optimizeReplicaLayout"));
        QVERIFY(optimize);
        optimize->click();
        QTRY_VERIFY(visibleLayoutPreview(screen));
        const QPoint original = windows[0]->pos();
        windows.last()->hide();
        QTest::keyClick(visibleLayoutPreview(screen), Qt::Key_Return);
        QTRY_VERIFY(!visibleLayoutPreview());
        QCOMPARE(windows[0]->pos(), original);
        windows.last()->show();

        optimize->click();
        QTRY_VERIFY(visibleLayoutPreview(screen));
        auto* preview = visibleLayoutPreview(screen);
        QTRY_COMPARE(preview->geometry(), screen->geometry());
        if (secondaryScreen) {
            QTRY_VERIFY(visibleLayoutPreview(secondaryScreen));
            QTRY_COMPARE(visibleLayoutPreview(secondaryScreen)->geometry(), secondaryScreen->geometry());
        }
        const auto image = preview->grab().toImage();
        const QPoint topLeft = preview->geometry().topLeft();
        auto* controls = secondaryScreen ? visibleLayoutPreview(secondaryScreen) : preview;
        auto* apply = controls->findChild<QPushButton*>(QStringLiteral("replicaLayoutPreviewAccept"));
        QVERIFY(apply);
        apply->click();
        QTRY_VERIFY(!visibleLayoutPreview());
        if (secondaryWindow) { QVERIFY(secondaryScreen->availableGeometry().contains(secondaryWindow->geometry())); }
        QCOMPARE(windows[0]->y(), windows[1]->y());
        QCOMPARE(windows[2]->x(), windows[3]->x());
        QList<QColor> borders;
        for (const auto* window : windows) {
            const auto rect = window->geometry().translated(-topLeft);
            const QPoint edge(rect.left() + 1, rect.center().y());
            borders.append(image.pixelColor(edge * image.devicePixelRatio()));
        }
        QCOMPARE(borders[0], borders[1]);
        QCOMPARE(borders[2], borders[3]);
        QVERIFY(borders[0] != borders[2]);
    }

    void visibilitySwitchHidesWithoutClosingReplica()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        auto* window = manager.createReplica();
        auto* row = manager.replicaRows().first();
        auto* visibility = row->findChild<QCheckBox*>(QStringLiteral("replicaVisibility"));
        QVERIFY(visibility != nullptr);
        QVERIFY(window->isVisible());

        visibility->setChecked(false);
        QCoreApplication::processEvents();
        QVERIFY(!window->isVisible());
        QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
        QCOMPARE(manager.replicaRows().size(), 1);

        visibility->setChecked(true);
        QCoreApplication::processEvents();
        QVERIFY(window->isVisible());
    }

    void closingOneReplicaLeavesTheOthersAlive()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        QPointer<ReplicaWindow> first = manager.createReplica();
        auto* second = manager.createReplica();
        auto* third = manager.createReplica();
        const auto id = first->replicaId();
        QPointer<ReplicaRow> row = manager.registry().row(id);
        QVERIFY(row);

        emit row->closeRequested();
        QVERIFY(first && first->isClosing());
        QVERIFY(manager.services_.replicas.contains(id));
        QCOMPARE(manager.registry().window(id), first.data());
        QCOMPARE(manager.registry().row(id), row.data());

        QTRY_VERIFY(first.isNull() && row.isNull());
        QVERIFY(!manager.services_.replicas.contains(id));
        QVERIFY(!manager.registry().window(id));
        QVERIFY(!manager.registry().row(id));
        QCOMPARE(manager.registry().size(), 2);
        QCOMPARE(manager.activeReplicaCount(), std::size_t{2});
        QCOMPARE(manager.replicaRows().size(), 2);
        QCOMPARE(manager.replicaWindows(), (QList<ReplicaWindow*>{second, third}));
        QCOMPARE(manager.countLabel()->text(), QStringLiteral("2 个小窗"));
    }

    void closingManagerDestroysEveryReplica()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        static_cast<void>(manager.createReplica());
        static_cast<void>(manager.createReplica());
        static_cast<void>(manager.createReplica());
        QList<QPointer<ReplicaWindow>> windows;
        for (auto* window : manager.replicaWindows()) {
            windows.append(window);
        }

        manager.close();
        QCoreApplication::processEvents();

        QCOMPARE(manager.activeReplicaCount(), std::size_t{0});
        for (const auto& window : windows) {
            QVERIFY(window.isNull());
        }
    }


    void homeHasTenTabsAndCreateButton()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();

        auto* tabs = manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
        QVERIFY(tabs != nullptr);
        QCOMPARE(tabs->count(), 10);
        QCOMPARE(tabs->tabText(0), QStringLiteral("首页"));
        QCOMPARE(tabs->tabText(1), QStringLiteral("小窗列表"));
        QCOMPARE(tabs->tabText(2), QStringLiteral("区域预设"));
        QCOMPARE(tabs->tabText(3), QStringLiteral("图色逻辑"));
        QCOMPARE(tabs->tabText(4), QStringLiteral("逻辑列表"));
        QCOMPARE(tabs->tabText(5), QStringLiteral("多开管理"));
        QCOMPARE(tabs->tabText(6), QStringLiteral("快捷功能键"));
        QCOMPARE(tabs->tabText(7), QStringLiteral("页面分区"));
        QCOMPARE(tabs->tabText(8), QStringLiteral("远征计时"));
        QCOMPARE(tabs->tabText(9), QStringLiteral("摸鱼桌宠"));

        auto* button = manager.findChild<QPushButton*>(QStringLiteral("createButton"));
        QVERIFY(button != nullptr);
        QVERIFY(button->isVisible());
    }

    void quickSwitchTracksReplacedConfigurationWithoutSavingOnRefresh()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* controller = manager.quickSwitchController_;
        QSignalSpy saves(controller, &QuickSwitchController::persistRequested);
        auto* activation = manager.findChild<QCheckBox*>("activateSourceOnColorLogicTrigger");
        auto* cooldown = manager.findChild<QDoubleSpinBox*>("automaticActivationCooldown");
        auto* quiet = manager.findChild<QDoubleSpinBox*>("automaticActivationMouseQuietPeriod");
        auto* recent = manager.findChild<QSpinBox*>("triggerSwitchRecentSeconds");
        auto* from = manager.findChild<QComboBox*>("logicShortcutFromRule");
        QVERIFY(activation && cooldown && quiet && recent && from);

        AppConfig replacement;
        replacement.activateSourceOnColorLogicTrigger = false;
        replacement.automaticActivationCooldownMs = 3000;
        replacement.automaticActivationMouseQuietPeriodMs = 2300;
        replacement.quickSwitch.triggerSwitchRecentSeconds = 23;
        ColorRule rule;
        rule.number = 72;
        replacement.colorRules = {rule};
        manager.services_.config = replacement;
        controller->refresh();
        QCOMPARE(saves.count(), 0);
        QVERIFY(!activation->isChecked());
        QCOMPARE(cooldown->value(), 3.0);
        QCOMPARE(quiet->value(), 2.3);
        QCOMPARE(recent->value(), 23);
        QVERIFY(from->findData(72) >= 0);

        activation->setChecked(true);
        recent->setValue(35);
        QCOMPARE(saves.count(), 2);
        QVERIFY(manager.services_.config.activateSourceOnColorLogicTrigger);
        QCOMPARE(manager.services_.config.quickSwitch.triggerSwitchRecentSeconds, 35);
    }

    void logicShortcutEditorPersistsAndRefreshesTargets()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        manager.show();
        manager.findChild<QTabWidget*>("mainTabs")->setCurrentIndex(6);
        auto* page = manager.findChild<QuickFunctionKeysPage*>();
        auto* toggle = page->findChild<QPushButton*>("logicShortcutsToggle");
        auto* shift = page->findChild<QCheckBox*>("logicShortcutShift");
        auto* listen = page->findChild<QPushButton*>("listenLogicShortcutKey");
        auto* from = page->findChild<QComboBox*>("logicShortcutFromRule");
        auto* requireTriggered = page->findChild<QCheckBox*>("logicShortcutRequireTriggered");
        auto* to = page->findChild<QComboBox*>("logicShortcutToRule");
        auto* add = page->findChild<QPushButton*>("addLogicShortcut");
        auto* remove = page->findChild<QPushButton*>("removeLogicShortcut");
        auto* list = page->findChild<QListWidget*>("logicShortcutList");
        QVERIFY(toggle && shift && listen && from && requireTriggered && to && add && remove && list);
        if (!shift->isVisible()) { toggle->click(); }
        QVERIFY(shift->isVisible());
        QVERIFY(!add->isEnabled());
        ColorRule rule; rule.number = 72; rule.note = QStringLiteral("反预警");
        ColorRule warning; warning.number = 41; warning.note = QStringLiteral("本地预警");
        manager.services_.config.colorRules = {warning, rule};
        manager.services_.colorLogic.refreshRules();
        QCOMPARE(from->currentText(), QStringLiteral("无"));
        QCOMPARE(to->currentText(), QStringLiteral("无"));
        QCOMPARE(requireTriggered->text(), QStringLiteral("需要触发状态"));
        QVERIFY(!requireTriggered->isEnabled());
        QVERIFY(!requireTriggered->isChecked());
        shift->click();
        listen->click();
        emit manager.services_.shortcuts.inputCaptured("KeyboardVK:a0:0");
        QVERIFY(listen->isChecked());
        emit manager.services_.shortcuts.inputCaptured("KeyboardVK:52:0");
        QVERIFY(!listen->isChecked());
        QVERIFY(!add->isEnabled());
        from->setCurrentIndex(from->findData(41));
        QVERIFY(requireTriggered->isEnabled());
        QVERIFY(!requireTriggered->isChecked());
        requireTriggered->click();
        to->setCurrentIndex(to->findData(41));
        QVERIFY(!add->isEnabled());
        to->setCurrentIndex(to->findData(72));
        QVERIFY(add->isEnabled());
        add->click();
        QCOMPARE(list->count(), 1);
        QVERIFY(list->item(0)->text().contains("Shift+"));
        QVERIFY(list->item(0)->text().contains(warning.note));
        QVERIFY(list->item(0)->text().contains(QStringLiteral("（需要触发状态）")));
        QVERIFY(list->item(0)->text().contains(rule.note));
        listen->click();
        emit manager.services_.shortcuts.inputCaptured("KeyboardVK:52:0");
        from->setCurrentIndex(from->findData(0));
        QVERIFY(!requireTriggered->isEnabled());
        QVERIFY(!requireTriggered->isChecked());
        QVERIFY(!add->isEnabled());
        listen->click();
        emit manager.services_.shortcuts.inputCaptured("KeyboardVK:53:0");
        add->click();
        from->setCurrentIndex(from->findData(72));
        to->setCurrentIndex(to->findData(0));
        QVERIFY(requireTriggered->isEnabled());
        QVERIFY(!requireTriggered->isChecked());
        requireTriggered->click();
        listen->click();
        emit manager.services_.shortcuts.inputCaptured("KeyboardVK:54:0");
        add->click();
        QCOMPARE(list->count(), 3);
        QVERIFY(list->item(1)->text().contains(QStringLiteral("无")));
        QVERIFY(!list->item(1)->text().contains(requireTriggered->text()));
        QVERIFY(list->item(2)->text().contains(requireTriggered->text()));
        QVERIFY(list->item(2)->text().endsWith(QStringLiteral("无")));
        AppConfig saved;
        QVERIFY(store.load(saved));
        QCOMPARE(saved.quickSwitch.logicShortcuts, (QList<LogicShortcut>{
            {"KeyboardVK:52:0", Qt::ShiftModifier, 41, 72, true},
            {"KeyboardVK:53:0", Qt::ShiftModifier, 0, 72},
            {"KeyboardVK:54:0", Qt::ShiftModifier, 72, 0, true}}));
        manager.services_.config.colorRules = {warning};
        manager.services_.colorLogic.refreshRules();
        QCOMPARE(from->currentIndex(), -1);
        QVERIFY(!requireTriggered->isEnabled());
        QVERIFY(!requireTriggered->isChecked());
        QVERIFY(list->item(0)->text().contains(QStringLiteral("已停用")));
        QVERIFY(list->item(2)->text().contains(QStringLiteral("已停用")));
        list->setCurrentRow(0);
        remove->click();
        QCOMPARE(list->count(), 2);
        QVERIFY(store.load(saved));
        QCOMPARE(saved.quickSwitch.logicShortcuts.size(), 2);
        saved.quickSwitch.logicShortcuts = {{"KeyboardVK:52:0", Qt::ShiftModifier, kLegacyAnyLogicRule, 41}};
        page->setLogicRules(saved.colorRules, saved.quickSwitch.logicShortcuts);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("旧设置")));
    }

    void switchingShortcutTabsCancelsCaptureAndRoutesOnlyToTheListeningPage()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        manager.show();
        auto* tabs = manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
        auto* accounts = manager.findChild<AccountSwitchController*>();
        QVERIFY(tabs && accounts && tabs->count() > 6);
        auto* switching = tabs->widget(5)->findChild<QuickSwitchPage*>();
        auto* functionsPage = tabs->widget(6)->findChild<QuickFunctionKeysPage*>(
            QStringLiteral("quickFunctionKeysPage"));
        QVERIFY(switching && functionsPage);
        auto* previous = switching->findChild<QPushButton*>(QStringLiteral("listenPreviousClientKey"));
        auto* trigger = functionsPage->findChild<QPushButton*>(QStringLiteral("listenTriggerSwitchKey"));
        auto* label = functionsPage->findChild<QLabel*>(QStringLiteral("triggerSwitchKeyValue"));
        QVERIFY(previous && trigger && label);
        QVERIFY(!functionsPage->findChild<QTableWidget*>());
        QVERIFY(switching->findChild<QTableWidget*>(QStringLiteral("accountsTable")));
        QVERIFY(!switching->findChild<QPushButton*>(trigger->objectName()));
        QVERIFY(!functionsPage->findChild<QPushButton*>(previous->objectName()));
        const QString spaceLabel = QStringLiteral("空格");
        QCOMPARE(label->text(), spaceLabel);
        QCOMPARE(manager.services_.config.quickSwitch.triggerSwitchKey, QStringLiteral("KeyboardVK:20:0"));

        tabs->setCurrentIndex(5);
        previous->click();
        QVERIFY(previous->isChecked() && accounts->quickSwitchCaptureActive_);
        tabs->setCurrentIndex(6);
        QVERIFY(!previous->isChecked() && !accounts->quickSwitchCaptureActive_);
        trigger->click();
        emit manager.services_.shortcuts.inputCaptured(QStringLiteral("Mouse4"));
        QVERIFY(trigger->isChecked() && accounts->quickSwitchCaptureActive_);
        QCOMPARE(label->text(), spaceLabel);
        auto* toggle = functionsPage->findChild<QPushButton*>(QStringLiteral("automaticSwitchToggle"));
        QVERIFY(toggle);
        toggle->click();
        QVERIFY(!trigger->isChecked() && !accounts->quickSwitchCaptureActive_);
        toggle->click();
        trigger->click();
        QVERIFY(trigger->isChecked() && accounts->quickSwitchCaptureActive_);
        tabs->setCurrentIndex(5);
        QVERIFY(!trigger->isChecked() && !accounts->quickSwitchCaptureActive_);

        previous->click();
        emit manager.services_.shortcuts.inputCaptured(QStringLiteral("Mouse4"));
        QVERIFY(!previous->isChecked() && !accounts->quickSwitchCaptureActive_);
        tabs->setCurrentIndex(6);
        trigger->click();
        emit manager.services_.shortcuts.inputCaptured(QStringLiteral("KeyboardVK:70:0"));
        QVERIFY(!trigger->isChecked() && !accounts->quickSwitchCaptureActive_);
        QVERIFY(label->text() != spaceLabel);
        AppConfig saved;
        QVERIFY(JsonConfigStore(directory.path()).load(saved));
        QCOMPARE(saved.quickSwitch.previousClientKeys, (QStringList{"PageUp", "Mouse4"}));
        QCOMPARE(saved.quickSwitch.triggerSwitchKey, QStringLiteral("KeyboardVK:70:0"));
    }

    void multiAccountMembershipTogglesAcrossTheWholeCell()
    {
        QuickSwitchPage page;
        page.setAccounts({QStringLiteral("EVE - A")}, {});
        page.resize(800, 700);
        page.show();
        auto* table = page.findChild<QTableWidget*>(QStringLiteral("accountsTable"));
        auto* members = page.findChild<QTableWidget*>(QStringLiteral("cycleMembersTable"));
        QVERIFY(table && members);
        QSignalSpy changed(&page, &QuickSwitchPage::cycleGroupChanged);
        auto* cell = table->item(0, 0);
        QVERIFY(cell);
        const auto rect = table->visualItemRect(cell);
        QVERIFY(table->viewport()->rect().contains(rect));

        QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, rect.bottomRight() - QPoint(1, 1));
        QCOMPARE(cell->checkState(), Qt::Checked);
        QCOMPARE(members->rowCount(), 1);
        QCOMPARE(changed.count(), 1);

        QTest::mouseClick(table->viewport(), Qt::RightButton, {}, rect.center());
        QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualItemRect(table->item(0, 1)).center());
        QCOMPARE(changed.count(), 1);

        QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, rect.topLeft() + QPoint(1, 1));
        QCOMPARE(cell->checkState(), Qt::Unchecked);
        QCOMPARE(members->rowCount(), 0);
        QCOMPARE(changed.count(), 2);

        QTest::keyClick(table, Qt::Key_Space);
        QCOMPARE(cell->checkState(), Qt::Checked);
        QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, rect.center());
        QCOMPARE(cell->checkState(), Qt::Unchecked);
        QCOMPARE(changed.count(), 4);
    }

    void multiAccountMembershipBackgroundFollowsEditedGroup()
    {
        QuickSwitchPage page;
        page.setStyleSheet(appStyleSheet(AppTheme::Black));
        QuickSwitchConfig config;
        config.cycleGroups[0].members = {QStringLiteral("EVE - B")};
        page.setAccounts({QStringLiteral("EVE - A"), QStringLiteral("EVE - B")}, config);
        page.resize(800, 700);
        page.show();
        auto* table = page.findChild<QTableWidget*>(QStringLiteral("accountsTable"));
        auto* edit = page.findChild<QComboBox*>(QStringLiteral("editCycleGroup"));
        QVERIFY(table && edit);
        const auto rect = table->visualItemRect(table->item(1, 0));
        const auto background = [&] {
            const auto image = table->viewport()->grab(rect).toImage();
            return std::pair{image.pixelColor(3, 3), image.pixelColor(image.width() - 4, image.height() - 4)};
        };

        const auto checked = background();
        QCOMPARE(checked.first, QColor(11, 116, 102));
        QCOMPARE(checked.second, checked.first);
        edit->setCurrentIndex(1);
        const auto unchecked = background();
        QVERIFY(unchecked.first != checked.first);
        QVERIFY(unchecked.second != checked.second);
        edit->setCurrentIndex(0);
        QCOMPARE(background(), checked);
        QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, rect.center());
        edit->setFocus();
        QCOMPARE(background(), unchecked);
    }

    void multiAccountPageEditsGroupsIndependentlyAndPersistsTheActiveOrder()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        AppConfig config;
        config.quickSwitch.triggerSwitchKey = QStringLiteral("KeyboardVK:71:0");
        config.quickSwitch.triggerSwitchRecentSeconds = 23;
        config.quickSwitch.accounts = {{"EVE - A", "Zulu"}, {"EVE - Offline", "Away"}};
        config.quickSwitch.cycleGroups[3].members = {"EVE - Offline", "EVE - A"};
        QVERIFY(store.save(config));
        const auto reset = qScopeGuard([count = mockWindowCount] { mockWindowCount = count; });
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* page = manager.findChild<QuickSwitchPage*>();
        auto* keys = manager.findChild<QuickFunctionKeysPage*>();
        QVERIFY(page && keys);
        auto* recent = keys->findChild<QSpinBox*>(QStringLiteral("triggerSwitchRecentSeconds"));
        auto* label = keys->findChild<QLabel*>(QStringLiteral("triggerSwitchKeyValue"));
        QVERIFY(recent && label);
        QVERIFY(!label->text().isEmpty() && label->text() != QStringLiteral("空格"));
        QCOMPARE(recent->value(), 23);
        recent->setValue(35);

        auto* table = page->findChild<QTableWidget*>(QStringLiteral("accountsTable"));
        auto* members = page->findChild<QTableWidget*>(QStringLiteral("cycleMembersTable"));
        auto* refresh = page->findChild<QPushButton*>(QStringLiteral("refreshAccounts"));
        auto* active = page->findChild<QComboBox*>(QStringLiteral("activeCycleGroup"));
        auto* edit = page->findChild<QComboBox*>(QStringLiteral("editCycleGroup"));
        auto* name = page->findChild<QLineEdit*>(QStringLiteral("cycleGroupName"));
        auto* resetOrder = page->findChild<QPushButton*>(QStringLiteral("resetCycleOrder"));
        QVERIFY(table && members && refresh && active && edit && name && resetOrder);
        QCOMPARE(active->count(), 5);
        QCOMPARE(edit->count(), 4);
        QCOMPARE(active->currentIndex(), 0);
        QCOMPARE(table->rowCount(), 1);
        setMockWindow(1, 456, L"EVE - B");
        mockWindowCount = 2;
        refresh->click();
        QCOMPARE(table->rowCount(), 2);
        edit->setCurrentIndex(0);
        name->setText(QStringLiteral("运输"));
        QVERIFY(QMetaObject::invokeMethod(name, "editingFinished"));
        for (int row = 0; row < 2; ++row) {
            QVERIFY(table->item(row, 0));
            table->item(row, 0)->setCheckState(Qt::Checked);
        }
        QCOMPARE(members->rowCount(), 2);
        const auto first = [&] { return members->item(0, 0)->data(Qt::UserRole).toString(); };
        QCOMPARE(first(), QStringLiteral("EVE - B"));
        auto* nickname = qobject_cast<QLineEdit*>(table->cellWidget(0, 2));
        QVERIFY(nickname);
        QCOMPARE(nickname->text(), QStringLiteral("Zulu"));
        nickname->setText(QStringLiteral("  Able  "));
        QVERIFY(QMetaObject::invokeMethod(nickname, "editingFinished"));
        QCOMPARE(first(), QStringLiteral("EVE - A"));
        auto* down = page->findChild<QPushButton*>(QStringLiteral("moveCycleMemberDown0"));
        QVERIFY(down);
        down->click();
        QCOMPARE(first(), QStringLiteral("EVE - B"));
        active->setCurrentIndex(1);
        edit->setCurrentIndex(3);
        QCOMPARE(active->currentIndex(), 1);
        QCOMPARE(members->rowCount(), 2); // The offline member is still editable.
        active->setCurrentIndex(4);
        QCOMPARE(manager.services_.config.quickSwitch.activeCycleGroup, 3);
        active->setCurrentIndex(1);

        AppConfig saved;
        QVERIFY(store.load(saved));
        QCOMPARE(saved.quickSwitch.triggerSwitchKey, config.quickSwitch.triggerSwitchKey);
        QCOMPARE(saved.quickSwitch.triggerSwitchRecentSeconds, 35);
        QCOMPARE(accountNickname("EVE - A", saved.quickSwitch.accounts), QStringLiteral("Able"));
        QCOMPARE(accountNickname("EVE - Offline", saved.quickSwitch.accounts), QStringLiteral("Away"));
        QCOMPARE(saved.quickSwitch.activeCycleGroup, 0);
        QCOMPARE(saved.quickSwitch.cycleGroups[0].name, QStringLiteral("运输"));
        QVERIFY(saved.quickSwitch.cycleGroups[0].customOrder);
        QCOMPARE(saved.quickSwitch.cycleGroups[0].members, (QStringList{"EVE - B", "EVE - A"}));
        QCOMPARE(saved.quickSwitch.cycleGroups[3].members.size(), 2);

        edit->setCurrentIndex(0);
        QCOMPARE(first(), QStringLiteral("EVE - B"));
        resetOrder->click();
        QCOMPARE(first(), QStringLiteral("EVE - A"));
        active->setCurrentIndex(0);
        QVERIFY(store.load(saved));
        QVERIFY(!saved.quickSwitch.cycleGroups[0].customOrder);
        QCOMPARE(saved.quickSwitch.activeCycleGroup, -1);

        edit->setCurrentIndex(3);
        const int offlineRow = first() == QStringLiteral("EVE - Offline") ? 0 : 1;
        auto* remove = qobject_cast<QPushButton*>(members->cellWidget(offlineRow, 3));
        QVERIFY(remove);
        remove->click();
        QCOMPARE(members->rowCount(), 1);
        QVERIFY(store.load(saved));
        QCOMPARE(saved.quickSwitch.cycleGroups[3].members, QStringList{"EVE - A"});
        QCOMPARE(accountNickname("EVE - Offline", saved.quickSwitch.accounts), QStringLiteral("Away"));
    }

    void pagesKeepOneVerticalScrollAreaAtMinimumWindowSize()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.resize(720, 480);
        manager.show();

        auto* tabs = manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
        auto* switching = manager.findChild<QuickSwitchPage*>();
        auto* pet = manager.findChild<DesktopPetPage*>();
        auto* logic = manager.findChild<LogicListPage*>();
        QVERIFY(tabs && switching && pet && logic);

        QStringList accounts;
        QList<ColorRule> rules;
        QList<LogicBindingConfig> bindings;
        for (int index = 1; index <= 15; ++index) {
            accounts.append(QStringLiteral("EVE - Account %1").arg(index));
            ColorRule rule;
            rule.number = index;
            rules.append(rule);
            LogicBindingConfig binding;
            binding.id = QString::number(index);
            binding.ruleNumber = index;
            binding.sourceTitle = accounts.back();
            bindings.append(binding);
        }
        QuickSwitchConfig config;
        config.cycleGroups[0].members = accounts;
        switching->setAccounts(accounts, config);
        pet->setColorRules(rules);
        auto* rulesToggle = pet->findChild<QPushButton*>(QStringLiteral("desktopPetRulesToggle"));
        QVERIFY(rulesToggle);
        rulesToggle->setChecked(true);
        logic->setConfiguration(rules, bindings, {}, {});
        auto* calculate = manager.findChild<QPushButton*>(QStringLiteral("calculateExpeditionExpiry"));
        QVERIFY(calculate);
        for (int index = 0; index < 10; ++index) {
            calculate->click();
        }

        const QStringList scrollNames{
            QStringLiteral("homeScroll"), QStringLiteral("replicaListScroll"), {},
            {}, {}, QStringLiteral("quickSwitchPageScroll"), QStringLiteral("quickFunctionKeysPageScroll"), {},
            QStringLiteral("expeditionTimingPageScroll"), QStringLiteral("desktopPetPageScrollArea"),
        };
        QCOMPARE(tabs->count(), scrollNames.size());
        for (int index = 0; index < tabs->count(); ++index) {
            tabs->setCurrentIndex(index);
            QCoreApplication::processEvents();
            auto* page = tabs->currentWidget();
            auto areas = page->findChildren<QScrollArea*>();
            if (auto* area = qobject_cast<QScrollArea*>(page)) {
                areas.prepend(area);
            }
            const auto& expected = scrollNames.at(index);
            QCOMPARE(areas.size(), expected.isEmpty() ? 0 : 1);
            if (!areas.isEmpty()) {
                QCOMPARE(areas.front()->objectName(), expected);
                QCOMPARE(areas.front()->horizontalScrollBar()->maximum(), 0);
                if (expected == QStringLiteral("quickSwitchPageScroll")
                    || expected == QStringLiteral("expeditionTimingPageScroll")
                    || expected == QStringLiteral("desktopPetPageScrollArea")) {
                    QVERIFY(areas.front()->verticalScrollBar()->maximum() > 0);
                    for (auto* table : page->findChildren<QTableWidget*>()) {
                        QCOMPARE(table->verticalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
                        QCOMPARE(table->verticalScrollBar()->maximum(), 0);
                        const auto lastRow = table->rowCount() - 1;
                        QVERIFY(lastRow >= 0);
                        QWidget* lastEditor = table->cellWidget(lastRow, 1);
                        if (table->objectName() == QStringLiteral("accountsTable")) {
                            lastEditor = table->cellWidget(lastRow, 2);
                        } else if (table->objectName() == QStringLiteral("cycleMembersTable")) {
                            lastEditor = table->cellWidget(lastRow, 3);
                            for (int column : {1, 2, 3}) {
                                const auto* action = table->cellWidget(lastRow, column);
                                QVERIFY(action);
                                QVERIFY(action->height() >= action->sizeHint().height());
                                QVERIFY2(action->width() >= action->sizeHint().width(),
                                    qPrintable(QStringLiteral("%1 width %2, expected at least %3")
                                        .arg(action->objectName()).arg(action->width())
                                        .arg(action->sizeHint().width())));
                            }
                        }
                        QVERIFY(lastEditor);
                        const auto center = lastEditor->rect().center();
                        const auto contentPoint = lastEditor->mapTo(areas.front()->widget(), center);
                        areas.front()->ensureVisible(contentPoint.x(), contentPoint.y(), 0, lastEditor->height());
                        QCoreApplication::processEvents();
                        QVERIFY2(lastEditor->visibleRegion().contains(center),
                            qPrintable(QStringLiteral("%1 editor %2, viewport %3, center %4, visible %5")
                                .arg(table->objectName(), QDebug::toString(lastEditor->geometry()),
                                     QDebug::toString(table->viewport()->rect()),
                                     QDebug::toString(lastEditor->mapTo(&manager, center)),
                                     QDebug::toString(lastEditor->visibleRegion()))));
                        const int beforeWheel = areas.front()->verticalScrollBar()->value();
                        QVERIFY(beforeWheel > 0);
                        QTest::wheelEvent(manager.windowHandle(),
                            lastEditor->mapTo(&manager, lastEditor->rect().center()), QPoint(0, 120));
                        QVERIFY(areas.front()->verticalScrollBar()->value() < beforeWheel);
                    }
                }
            }
        }

        QCOMPARE(manager.size(), QSize(720, 480));
        QVERIFY(tabs->tabBar()->rect().contains(tabs->tabBar()->tabRect(0)));
        QVERIFY(tabs->tabBar()->rect().contains(tabs->tabBar()->tabRect(tabs->count() - 1)));

        tabs->setCurrentWidget(logic);
        QCoreApplication::processEvents();
        auto* logicTable = logic->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
        QVERIFY(logicTable && logicTable->verticalScrollBar()->maximum() > 0);
        QCOMPARE(logicTable->horizontalScrollBar()->maximum(), 0);
        const int firstBindingRow = logicDataRow(logicTable, 0);
        QVERIFY(firstBindingRow >= 0);
        const auto* removeButton = qobject_cast<QPushButton*>(logicTable->cellWidget(firstBindingRow, 4));
        QVERIFY(removeButton);
        QCOMPARE(removeButton->text(), QStringLiteral("移除"));
        QVERIFY(removeButton->width() >= removeButton->sizeHint().width());
        QVERIFY(logicTable->viewport()->rect().contains(removeButton->geometry()));
        QTest::wheelEvent(manager.windowHandle(),
            logicTable->viewport()->mapTo(&manager, logicTable->viewport()->rect().center()),
            QPoint(0, -120));
        QVERIFY(logicTable->verticalScrollBar()->value() > 0);
    }

    void clickingExpeditionTimingTabAlwaysSynchronizesCurrentTime()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();

        auto* tabs = manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
        auto* startTime = manager.findChild<QDateTimeEdit*>(
            QStringLiteral("expeditionStartTime"));
        QVERIFY(tabs != nullptr);
        QVERIFY(startTime != nullptr);

        const int expeditionTab = 8;
        tabs->setCurrentIndex(expeditionTab);
        QCoreApplication::processEvents();
        const QDateTime stale(QDate(2000, 1, 1), QTime(0, 0));
        startTime->setDateTime(stale);
        QTest::mouseClick(
            tabs->tabBar(), Qt::LeftButton, Qt::NoModifier,
            tabs->tabBar()->tabRect(expeditionTab).center());
        QVERIFY(startTime->dateTime() != stale);

        startTime->setDateTime(stale);
        QTest::mouseClick(
            tabs->tabBar(), Qt::LeftButton, Qt::NoModifier,
            tabs->tabBar()->tabRect(expeditionTab).center());
        QVERIFY(startTime->dateTime() != stale);
        QCOMPARE(startTime->dateTime().time().second(), 0);
    }

    void regionPresetAdjustmentRequestsPreviewDirectly()
    {
        RegionPresetPage page;
        const RegionPreset original{QStringLiteral("原范围"), QRect(30, 40, 90, 50)};
        const RegionPreset expanded{QStringLiteral("已扩充"), QRect(12, 23, 60, 40),
                                    1500, {}, QMargins(1, 2, 3, 4)};
        page.setPresets({original, expanded});
        page.show();
        auto* table = page.findChild<QTableWidget*>(QStringLiteral("regionPresetTable"));
        QVERIFY(table);
        auto* first = table->cellWidget(0, 6);
        auto* second = table->cellWidget(1, 6);
        QVERIFY(first && second);
        auto* adjust = first->findChild<QPushButton*>(QStringLiteral("expandRegionPreset"));
        auto* readjust = second->findChild<QPushButton*>(QStringLiteral("expandRegionPreset"));
        QVERIFY(adjust && readjust);
        QCOMPARE(adjust->text(), QStringLiteral("调整区域"));
        QCOMPARE(readjust->text(), adjust->text());
        for (auto* actions : {first, second}) {
            QCOMPARE(actions->findChildren<QPushButton*>().size(), 2);
            auto* remove = actions->findChild<QPushButton*>(QStringLiteral("deleteRegionPresetRow"));
            QVERIFY(remove);
            QCOMPARE(remove->text(), QStringLiteral("删除"));
        }

        QSignalSpy preview(&page, &RegionPresetPage::previewRequested);
        adjust->click();
        QVERIFY(!QApplication::activeModalWidget());
        QCOMPARE(preview.size(), 1);
        QCOMPARE(preview.first().first().value<RegionPreset>(), original);

        readjust->click();
        QVERIFY(!QApplication::activeModalWidget());
        QCOMPARE(preview.size(), 2);
        QCOMPARE(preview.last().first().value<RegionPreset>(), expanded);
    }

    void regionPresetGeometryCellsEditTheirOwnField_data()
    {
        QTest::addColumn<int>("column");
        QTest::addColumn<int>("value");
        QTest::addColumn<bool>("accept");
        QTest::addColumn<QRect>("expected");
        QTest::newRow("move X") << 1 << 70 << true << QRect(70, 23, 60, 40);
        QTest::newRow("move Y") << 2 << 0 << true << QRect(12, 0, 60, 40);
        QTest::newRow("grow width") << 3 << 95 << true << QRect(12, 23, 95, 40);
        QTest::newRow("shrink height") << 4 << 1 << true << QRect(12, 23, 60, 1);
        QTest::newRow("cancel") << 3 << 95 << false << QRect(12, 23, 60, 40);
    }

    void regionPresetGeometryCellsEditTheirOwnField()
    {
        QFETCH(int, column);
        QFETCH(int, value);
        QFETCH(bool, accept);
        QFETCH(QRect, expected);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        AppConfig config;
        config.regionPresets = {{QStringLiteral("第一行"), QRect(5, 6, 7, 8)},
            {QStringLiteral("第二行"), QRect(12, 23, 60, 40), 2500, {}, QMargins(1, 2, 3, 4)}};
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* table = manager.findChild<QTableWidget*>(QStringLiteral("regionPresetTable"));
        QVERIFY(table);
        const QString label = table->horizontalHeaderItem(column)->text();
        const int previous = table->item(1, column)->text().toInt();
        bool correctEditor = false;
        QTimer::singleShot(0, &manager, [&] {
            auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            if (!dialog) { return; }
            correctEditor = dialog->inputMode() == QInputDialog::IntInput
                && dialog->labelText() == label && dialog->intValue() == previous;
            dialog->setIntValue(value);
            if (accept) { dialog->accept(); }
            else { dialog->reject(); }
        });
        table->cellDoubleClicked(1, column);
        QVERIFY(correctEditor);
        QCOMPARE(table->item(1, column)->text().toInt(), accept ? value : previous);
        AppConfig saved;
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        config.regionPresets[1].region = expected;
        QCOMPARE(saved.regionPresets, config.regionPresets);
    }

    void regionPresetColumnsShareAvailableWidth()
    {
        RegionPresetPage page;
        page.setStyleSheet(appStyleSheet(AppTheme::Black));
        page.setPresets({{QStringLiteral("扫描窗口"), QRect(1234, 2345, 300, 180),
                          1500, {}, QMargins(1, 2, 3, 4)}});
        page.resize(760, 480);
        page.show();
        auto* table = page.findChild<QTableWidget*>(QStringLiteral("regionPresetTable"));
        QVERIFY(table);
        QCoreApplication::processEvents();
        QCOMPARE(table->horizontalScrollBar()->maximum(), 0);
        const int narrowNumber = table->columnWidth(1);
        const int narrowInterval = table->columnWidth(5);
        const int narrowAction = table->columnWidth(6);
        auto* actions = table->cellWidget(0, 6);
        QVERIFY(actions);
        const auto buttons = actions->findChildren<QPushButton*>();
        QCOMPARE(buttons.size(), 2);
        for (auto* button : buttons) {
            QVERIFY(actions->rect().contains(button->geometry()));
            QVERIFY2(button->width() >= button->minimumSizeHint().width(),
                     qPrintable(QStringLiteral("%1 width %2, minimum %3, cell %4")
                         .arg(button->text()).arg(button->width())
                         .arg(button->minimumSizeHint().width()).arg(actions->width())));
        }
        QCOMPARE(table->item(0, 0)->textAlignment(), int(Qt::AlignCenter));
        QVERIFY(narrowInterval >= 112);
        page.resize(1184, 480);
        QTRY_VERIFY(table->columnWidth(1) > narrowNumber);
        QVERIFY(table->columnWidth(0) < table->viewport()->width() / 3);
        for (int column = 1; column <= 4; ++column) {
            QCOMPARE(table->columnWidth(column), table->columnWidth(1));
            QVERIFY(table->columnWidth(column) >= 100);
        }
        QVERIFY(table->columnWidth(5) > narrowInterval);
        QCOMPARE(table->columnWidth(5), table->viewport()->width() * 12 / 100);
        QVERIFY(table->columnWidth(6) > narrowAction);
        QCOMPARE(table->horizontalScrollBar()->maximum(), 0);
    }

    void configurationPagesDisplayJsonDataAndExpectedColumns()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.regionPresets.append({QStringLiteral("扫描窗口"), QRect(10, 20, 300, 180)});
        config.colorRules.append({
            4, QStringLiteral("护盾"), QStringLiteral("红色"), QStringLiteral(">=20"),
            TriggerFeedback::Popup, QString{},
            PostTriggerAction::Loop});
        config.colorRules[0].triggerCondition2 = {
            QStringLiteral("白色"), QStringLiteral("<=5")};
        config.colorRules[0].triggerConditionRelation = TriggerConditionRelation::Or;
        config.colorRules[0].triggerLimitCount = 1;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);

        auto* presets = manager.findChild<QTableWidget*>(QStringLiteral("regionPresetTable"));
        QVERIFY(presets != nullptr);
        QCOMPARE(presets->rowCount(), 1);
        QCOMPARE(presets->columnCount(), 7);
        QCOMPARE(presets->item(0, 0)->text(), QStringLiteral("扫描窗口"));
        QCOMPARE(presets->item(0, 1)->text(), QStringLiteral("10"));
        QCOMPARE(presets->item(0, 4)->text(), QStringLiteral("180"));
        auto* interval = qobject_cast<QComboBox*>(presets->cellWidget(0, 5));
        QVERIFY(interval != nullptr);
        QCOMPARE(interval->currentData().toInt(), 1500);
        QCOMPARE(interval->itemData(0).toInt(), 0);
        QCOMPARE(interval->itemData(1).toInt(), 1500);
        QCOMPARE(interval->findData(500), -1);
        QCOMPARE(interval->findData(1000), -1);
        auto* rowDelete = presets->cellWidget(0, 6)->findChild<QPushButton*>(QStringLiteral("deleteRegionPresetRow"));
        QVERIFY(rowDelete != nullptr);
        QCOMPARE(rowDelete->text(), QStringLiteral("删除"));

        auto* rules = manager.findChild<QTableWidget*>(QStringLiteral("colorRuleTable"));
        QVERIFY(rules != nullptr);
        QCOMPARE(rules->rowCount(), 1);
        QCOMPARE(rules->columnCount(), 7);
        const QStringList headers{
            QStringLiteral("编号"), QStringLiteral("备注"), QStringLiteral("区域条件槽"),
            QStringLiteral("条件关系"), QStringLiteral("状态切换设置"),
            QStringLiteral("触发反馈"), QStringLiteral("触发后效果")};
        for (int column = 0; column < headers.size(); ++column) {
            QCOMPARE(rules->horizontalHeaderItem(column)->text(), headers[column]);
        }
        QCOMPARE(rules->item(0, 0)->text(), QStringLiteral("4"));
        QCOMPARE(rules->item(0, 1)->text(), QStringLiteral("护盾"));
        QVERIFY(rules->item(0, 2)->text().isEmpty());
        QCOMPARE(rules->item(0, 3)->text(), QStringLiteral("或（任一满足）"));
        QCOMPARE(rules->item(0, 4)->text(), QStringLiteral("无"));
        QCOMPARE(rules->item(0, 5)->text(), QStringLiteral("弹窗\n60 秒内最多 1 次"));
        QCOMPARE(rules->item(0, 6)->text(), QStringLiteral("正向循环"));

        QVERIFY(manager.findChild<QPushButton*>(QStringLiteral("addColorRule")) != nullptr);
        QVERIFY(manager.findChild<QPushButton*>(QStringLiteral("editColorRule")) != nullptr);
        QVERIFY(manager.findChild<QPushButton*>(QStringLiteral("deleteColorRule")) != nullptr);
        QVERIFY(manager.findChild<QPushButton*>(QStringLiteral("renameRegionPreset")) == nullptr);
        QVERIFY(manager.findChild<QPushButton*>(QStringLiteral("deleteRegionPreset")) == nullptr);
        QVERIFY(!manager.findChild<QPushButton*>(QStringLiteral("captureRegionPreset")));
        QVERIFY(!manager.findChild<QPushButton*>(QStringLiteral("saveRegionPresetConfiguration")));
    }

    void replicaRowSourceComboListsWindowsAndExposesState()
    {
        ReplicaRow row(1);
        auto* combo = row.findChild<QComboBox*>(QStringLiteral("sourceCombo"));
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->itemText(0), QStringLiteral("尚未选择窗口"));
        QCOMPARE(combo->count(), 1);

        row.setSourceOptions({
            WindowInfo{100, QStringLiteral("EVE Online - Alpha")},
            WindowInfo{200, QStringLiteral("EVE - MysteriousmanA")},
            WindowInfo{300, QStringLiteral("星战前夜：晨曦[Infinity] - 噩梦级")},
        });
        QCOMPARE(combo->count(), 4);
        QCOMPARE(combo->itemText(1), QStringLiteral("Alpha"));
        QCOMPARE(combo->itemText(2), QStringLiteral("MysteriousmanA"));
        QCOMPARE(combo->itemText(3), QStringLiteral("噩梦级"));
        QCOMPARE(
            combo->itemData(2).value<WindowInfo>().title,
            QStringLiteral("EVE - MysteriousmanA"));

        row.setSourceTitle(QStringLiteral("EVE - MysteriousmanB"));
        QCOMPARE(combo->currentText(), QStringLiteral("MysteriousmanB"));
        row.setSourceOptions({});
        QCOMPARE(combo->currentText(), QStringLiteral("MysteriousmanB"));

        row.setSourceOptions({
            WindowInfo{300, QStringLiteral("MysteriousmanB")},
        });
        QCOMPARE(combo->currentText(), QStringLiteral("MysteriousmanB"));
        QCOMPARE(combo->currentData().value<WindowInfo>().hwnd, std::uintptr_t{0});

        QVERIFY(row.visibilityChecked());
    }

    void sourceComboSelectionBindsSourceToReplica()
    {
        mockWindowCount = 2;
        setMockWindow(0, 100, L"EVE Online - Alpha");
        setMockWindow(1, 200, L"EVE - MysteriousmanA");

        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        auto* window = manager.createReplica();
        auto* row = manager.replicaRows().first();
        auto* combo = row->findChild<QComboBox*>(QStringLiteral("sourceCombo"));
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->count(), 3);
        QVERIFY(!window->source().has_value());

        QMetaObject::invokeMethod(combo, "activated", Qt::DirectConnection, Q_ARG(int, 1));
        QCoreApplication::processEvents();

        QVERIFY(window->source().has_value());
        QCOMPARE(window->source()->hwnd, std::uintptr_t{100});
        QCOMPARE(window->source()->title, QStringLiteral("EVE Online - Alpha"));

        mockWindowCount = 0;
    }

    void replicaRowOffersCopyButton()
    {
        ReplicaRow row(1);
        auto* close = row.findChild<QPushButton*>(QStringLiteral("closeButton"));
        auto* copy = row.findChild<QPushButton*>(QStringLiteral("copyReplica"));
        QVERIFY(close != nullptr);
        QVERIFY(copy != nullptr);
        QCOMPARE(copy->text(), QStringLiteral("复制"));

        QSignalSpy copyRequested(&row, &ReplicaRow::copyRequested);
        QTest::mouseClick(copy, Qt::LeftButton);
        QCOMPARE(copyRequested.count(), 1);
    }

    void copyButtonDuplicatesReplicaWithConfiguration()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.colorRules.append({1, QStringLiteral("红"), QStringLiteral("红色"), QStringLiteral(">=2"),
                                  TriggerFeedback::None, QString{}, PostTriggerAction::Loop});
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        auto* original = manager.createReplica();
        auto* row = manager.replicaRows().first();
        auto* interval = row->findChild<QComboBox*>(QStringLiteral("statisticsInterval"));
        QVERIFY(interval != nullptr);

        original->selectSource(WindowInfo{123, QStringLiteral("EVE Online - Alpha")});
        interval->setCurrentIndex(interval->findData(1500));
        original->setColorLogicSlot(1, 1);
        original->setColorLogicEnabled(true);

        auto* copyButton = row->findChild<QPushButton*>(QStringLiteral("copyReplica"));
        QVERIFY(copyButton != nullptr);
        QTest::mouseClick(copyButton, Qt::LeftButton);
        QCoreApplication::processEvents();

        QCOMPARE(manager.activeReplicaCount(), std::size_t{2});
        ReplicaWindow* copy = nullptr;
        for (auto* window : manager.replicaWindows()) {
            if (window->replicaId() != original->replicaId()) {
                copy = window;
            }
        }
        QVERIFY(copy != nullptr);
        QVERIFY(copy->source().has_value());
        QCOMPARE(copy->source()->hwnd, std::uintptr_t{123});
        QCOMPARE(copy->statisticsIntervalMs(), 1500);
        QCOMPARE(copy->colorLogicSlotRule(1), 0);
        QVERIFY(!copy->colorLogicEnabled());

        ReplicaRow* copyRow = nullptr;
        for (auto* r : manager.replicaRows()) {
            if (r->replicaId() == copy->replicaId()) {
                copyRow = r;
            }
        }
        QVERIFY(copyRow != nullptr);
        auto* copyCombo = copyRow->findChild<QComboBox*>(QStringLiteral("sourceCombo"));
        QVERIFY(copyCombo != nullptr);
        QCOMPARE(copyCombo->currentText(), QStringLiteral("Alpha"));
        auto* copyInterval = copyRow->findChild<QComboBox*>(QStringLiteral("statisticsInterval"));
        QVERIFY(copyInterval != nullptr);
        QCOMPARE(copyInterval->currentData().toInt(), 1500);
    }

    void syncToReplacesTargetWithACopyAndKeepsTheSource()
    {
        const auto restoreSources = qScopeGuard([count = mockWindowCount,
            first = mockWindows[0], second = mockWindows[1]] {
            mockWindowCount = count;
            mockWindows[0] = first;
            mockWindows[1] = second;
        });
        const WindowInfo source{123, QStringLiteral("EVE - Alpha")};
        const WindowInfo target{456, QStringLiteral("EVE - Beta")};
        setMockWindow(0, source.hwnd, L"EVE - Alpha");
        setMockWindow(1, target.hwnd, L"EVE - Beta");
        mockWindowCount = 2;

        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* sourceReplica = manager.createReplica();
        auto* oldTarget = manager.createReplica();
        QVERIFY(sourceReplica);
        QVERIFY(oldTarget);
        sourceReplica->selectSource(source);
        oldTarget->selectSource(target);
        const auto sourceId = sourceReplica->replicaId();
        const auto oldTargetId = oldTarget->replicaId();
        const auto sourceConfigId = manager.services_.replicas.desiredConfig(sourceId).id;
        const QRect region(10, 20, 300, 150);
        sourceReplica->setCapturedRegion(region);
        sourceReplica->setStatisticsInterval(2500);
        QSignalSpy targetClosed(oldTarget, &ReplicaWindow::closed);

        bool selectedTarget = false;
        QTimer::singleShot(0, &manager, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) { return; }
            const auto* choices = dialog->findChild<QListWidget*>(QStringLiteral("syncTargetWindowList"));
            if (!choices || choices->count() != 1
                || choices->item(0)->data(Qt::UserRole).value<WindowInfo>().hwnd != target.hwnd) {
                dialog->reject();
                return;
            }
            selectedTarget = true;
            dialog->accept();
        });

        emit manager.replicaRows().first()->syncToRequested();

        QVERIFY(selectedTarget);
        QCOMPARE(targetClosed.count(), 1);
        QTRY_VERIFY(!manager.services_.replicas.contains(oldTargetId));
        QCOMPARE(manager.activeReplicaCount(), std::size_t{2});
        const auto replicas = manager.replicaWindows();
        QCOMPARE(replicas.first(), sourceReplica);
        QVERIFY(sourceReplica->source());
        QCOMPARE(sourceReplica->source()->hwnd, source.hwnd);
        const auto* copy = replicas.last();
        QVERIFY(copy->source());
        QCOMPARE(copy->source()->hwnd, target.hwnd);
        QCOMPARE(copy->capturedRegion(), std::optional<QRect>(region));
        QCOMPARE(copy->statisticsIntervalMs(), 2500);
        const auto copyConfig = manager.services_.replicas.desiredConfig(copy->replicaId());
        QVERIFY(!copyConfig.id.isEmpty());
        QVERIFY(copyConfig.id != sourceConfigId);
        manager.close();
    }

    void borderFlashKeepsNonTriggeredReplicasWhite()
    {
        const auto restoreSources = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockWindowCount = count;
            mockWindows[0] = source;
        });
        setMockWindow(0, 123, L"EVE Online - Alpha");
        mockWindowCount = 1;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.colorRules.append({1, QStringLiteral("红"), QStringLiteral("红色"), QStringLiteral(">=2"),
                                  TriggerFeedback::None, QString{}, PostTriggerAction::Loop});
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        mockCaptureWidth = 2;
        mockCaptureHeight = 1;
        mockCaptureColors = {qRgb(255, 0, 0), qRgb(255, 0, 0)};
        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        auto* first = manager.createReplica();
        auto* second = manager.createReplica();

        ReplicaRow* firstRow = nullptr;
        for (auto* row : manager.replicaRows()) {
            if (row->replicaId() == first->replicaId()) {
                firstRow = row;
            }
        }
        QVERIFY(firstRow != nullptr);
        auto* interval = firstRow->findChild<QComboBox*>(QStringLiteral("statisticsInterval"));
        QVERIFY(interval != nullptr);
        bindGlobalRule(manager, first, config.colorRules.first());
        interval->setCurrentIndex(interval->findData(1500));
        first->selectSource(WindowInfo{123, QStringLiteral("EVE Online - Alpha")});
        second->selectSource(WindowInfo{123, QStringLiteral("EVE Online - Alpha")});

        QTRY_VERIFY_WITH_TIMEOUT(first->isFlashActive(), 2000);
        QCOMPARE(second->grab().toImage().pixelColor(1, 1), QColor(Qt::white));
        QTRY_COMPARE_WITH_TIMEOUT(first->grab().toImage().pixelColor(1, 1), QColor(Qt::black), 1000);
        QCOMPARE(second->grab().toImage().pixelColor(1, 1), QColor(Qt::white));

        mockCaptureColors = {qRgb(0, 0, 0), qRgb(0, 0, 0)};
        QTRY_VERIFY_WITH_TIMEOUT(!first->isFlashActive(), 2000);
        QCOMPARE(second->grab().toImage().pixelColor(1, 1), QColor(255, 255, 255));

        mockCaptureWidth = 0;
        mockCaptureHeight = 0;
        mockCaptureColors.clear();
    }

    void replicaRowShowsAndMovesWindowPosition()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        auto* window = manager.createReplica();
        auto* row = manager.replicaRows().first();
        auto* positionEdit = row->findChild<QLineEdit*>(QStringLiteral("windowPosition"));
        QVERIFY(positionEdit != nullptr);
        QCOMPARE(positionEdit->text(), QStringLiteral("%1,%2").arg(window->pos().x()).arg(window->pos().y()));

        window->move(300, 200);
        QCoreApplication::processEvents();
        QCOMPARE(positionEdit->text(), QStringLiteral("300,200"));

        positionEdit->setText(QStringLiteral("100,50"));
        QTest::keyClick(positionEdit, Qt::Key_Return);
        QCoreApplication::processEvents();
        QCOMPARE(window->pos(), QPoint(100, 50));

        positionEdit->setText(QStringLiteral("abc"));
        QTest::keyClick(positionEdit, Qt::Key_Return);
        QCOMPARE(positionEdit->text(), QStringLiteral("100,50"));
    }

    void replicaRowShowsCurrentSizeAndScaleFromCapturedRegion()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        auto* window = manager.createReplica();
        auto* row = manager.replicaRows().first();
        auto* sizeEdit = row->findChild<QLineEdit*>(QStringLiteral("windowSize"));
        auto* scaleEdit = row->findChild<QDoubleSpinBox*>(QStringLiteral("windowScale"));
        QVERIFY(sizeEdit != nullptr && scaleEdit != nullptr);
        QVERIFY(sizeEdit->isReadOnly());
        QVERIFY(!scaleEdit->isReadOnly());
        QVERIFY(!scaleEdit->isEnabled());
        QCOMPARE(sizeEdit->text(), QStringLiteral("360×240"));
        QCOMPARE(scaleEdit->value(), 0.0);

        window->selectSource(WindowInfo{123, QStringLiteral("EVE Online - Alpha")});
        window->setCapturedRegion(QRect(0, 0, 300, 200));
        QCoreApplication::processEvents();
        QVERIFY(scaleEdit->isEnabled());
        QCOMPARE(sizeEdit->text(), QStringLiteral("360×240"));
        QCOMPARE(scaleEdit->value(), 120.0);

        window->resize(600, 400);
        QCoreApplication::processEvents();
        QCOMPARE(sizeEdit->text(), QStringLiteral("600×400"));
        QCOMPARE(scaleEdit->value(), 200.0);
    }

    void replicaRowsFollowDragOrderAndPersistIt()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        auto* firstWindow = manager.createReplica();
        auto* secondWindow = manager.createReplica();
        auto* thirdWindow = manager.createReplica();
        firstWindow->move(100, 10);
        secondWindow->move(200, 20);
        thirdWindow->move(300, 30);
        QCoreApplication::processEvents();

        const auto initialRows = manager.replicaRows();
        QCOMPARE(initialRows.size(), 3);
        QCOMPARE(initialRows[0]->replicaId(), firstWindow->replicaId());
        QCOMPARE(initialRows[1]->replicaId(), secondWindow->replicaId());
        QCOMPARE(initialRows[2]->replicaId(), thirdWindow->replicaId());

        initialRows[2]->reorderRequested(
            thirdWindow->replicaId(), firstWindow->replicaId(), false);
        QCoreApplication::processEvents();
        const auto reorderedRows = manager.replicaRows();
        QCOMPARE(reorderedRows.size(), 3);
        QCOMPARE(manager.replicaWindows(), (QList<ReplicaWindow*>{thirdWindow, firstWindow, secondWindow}));
        const QList<ReplicaId> expectedIds{
            thirdWindow->replicaId(), firstWindow->replicaId(), secondWindow->replicaId()};
        QCOMPARE(manager.services_.replicas.ids(), expectedIds);
        QCOMPARE(reorderedRows[0]->replicaId(), thirdWindow->replicaId());
        QCOMPARE(reorderedRows[1]->replicaId(), firstWindow->replicaId());
        QCOMPARE(reorderedRows[2]->replicaId(), secondWindow->replicaId());

        QTest::qWait(650);
        JsonConfigStore store(path);
        AppConfig persisted;
        QString error;
        QVERIFY2(store.load(persisted, &error), qPrintable(error));
        QCOMPARE(persisted.replicas.size(), 3);
        QCOMPARE(persisted.replicas[0].position, QPoint(300, 30));
        QCOMPARE(persisted.replicas[1].position, QPoint(100, 10));
        QCOMPARE(persisted.replicas[2].position, QPoint(200, 20));
    }

    void replicasWithSameSourceFormCollapsibleGroup()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        auto* first = manager.createReplica();
        auto* second = manager.createReplica();
        auto* third = manager.createReplica();
        auto* fourth = manager.createReplica();
        const WindowInfo alpha{123, QStringLiteral("EVE Online - Alpha")};
        const WindowInfo beta{456, QStringLiteral("EVE Online - Beta")};
        first->selectSource(alpha);
        second->selectSource(alpha);
        third->selectSource(beta);
        fourth->selectSource(alpha);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();

        const auto rows = manager.replicaRows();
        QCOMPARE(rows.size(), 4);
        auto* collapseButton = rows[0]->groupHeader();
        QVERIFY(!collapseButton->isHidden());
        QVERIFY(collapseButton->text().contains(QStringLiteral("Alpha")));
        QVERIFY(collapseButton->text().contains(QStringLiteral("3 个小窗")));
        QVERIFY(rows[1]->groupHeader()->isHidden());
        QVERIFY(rows[3]->groupHeader()->isHidden());
        QVERIFY(!rows[2]->groupHeader()->isHidden());
        QVERIFY(rows[2]->groupHeader()->text().contains(QStringLiteral("Beta")));
        collapseButton->click();
        QCoreApplication::processEvents();
        QVERIFY(rows[0]->collapsed());
        QVERIFY(rows[1]->collapsed());
        QCOMPARE(static_cast<int>(!rows[0]->isHidden()) + static_cast<int>(!rows[1]->isHidden()), 1);

        auto* visibleRow = rows[0]->isHidden() ? rows[1] : rows[0];
        auto* status = visibleRow->findChild<QLabel*>(QStringLiteral("collapsedStatisticsStatus"));
        QVERIFY(status && !status->isHidden());
        QCOMPARE(status->text(), QStringLiteral("未统计"));
        rows[1]->setSamplingActive(true);
        QCOMPARE(status->text(), QStringLiteral("统计中 1/3"));
        QVERIFY(status->property("sampling").toBool());
        rows[1]->setSamplingActive(false);
        QCOMPARE(status->text(), QStringLiteral("未统计"));
        QVERIFY(!status->property("sampling").toBool());
        QCOMPARE(visibleRow->sourceCombo()->currentText(), QStringLiteral("Alpha"));
        auto* expandButton = visibleRow->findChild<QPushButton*>(
            QStringLiteral("collapseReplica"));
        expandButton->click();
        QCoreApplication::processEvents();
        QVERIFY(!rows[0]->collapsed());
        QVERIFY(!rows[1]->collapsed());
        QVERIFY(!rows[0]->isHidden() && !rows[1]->isHidden());
        QCOMPARE(rows[1]->sourceCombo()->currentText(), QStringLiteral("Alpha"));
        rows[1]->setSourceOptions({});
        QCOMPARE(rows[1]->sourceCombo()->currentText(), QStringLiteral("Alpha"));

        rows[3]->reorderRequested(fourth->replicaId(), third->replicaId(), false);
        QCoreApplication::processEvents();
        const auto regrouped = manager.replicaRows();
        QCOMPARE(regrouped[0]->replicaId(), first->replicaId());
        QCOMPARE(regrouped[1]->replicaId(), second->replicaId());
        QCOMPARE(regrouped[2]->replicaId(), fourth->replicaId());
        QVERIFY(!regrouped[0]->groupHeader()->isHidden());
        QVERIFY(regrouped[1]->groupHeader()->isHidden());
        QVERIFY(regrouped[2]->groupHeader()->isHidden());
        QVERIFY(regrouped[0]->groupHeader()->text().contains(QStringLiteral("3 个小窗")));

        auto* scroll = manager.findChild<QScrollArea*>(QStringLiteral("replicaListScroll"));
        auto* sticky = manager.findChild<QPushButton*>(QStringLiteral("stickyRoleHeader"));
        QVERIFY(scroll && sticky);
        manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"))->setCurrentIndex(1);
        const RegionPreset shield{QStringLiteral("护盾条"), QRect(12, 28, 120, 16)};
        const RegionPreset local{QStringLiteral("本地频道"), QRect(200, 60, 140, 80)};
        const RegionPreset overview{QStringLiteral("总览区"), QRect(80, 10, 160, 60)};
        for (auto* row : rows) { row->setRegionPresets({shield, local, overview}); }
        rows[0]->setCurrentRegion(shield.region);
        rows[1]->setCurrentRegion(local.region);
        rows[2]->setCurrentRegion(shield.region);
        rows[3]->setCurrentRegion(overview.region);
        rows[0]->setSamplingActive(true);
        rows[0]->setStatisticsColors({{QStringLiteral("红色")}});
        rows[0]->setPixelStatistics(12, 0);
        QCOMPARE(rows[0]->findChild<QLabel*>(QStringLiteral("replicaRegionName"))->text(), shield.name);
        QCOMPARE(rows[2]->findChild<QLabel*>(QStringLiteral("replicaRegionName"))->text(), shield.name);
        manager.setStyleSheet(appStyleSheet(AppTheme::White));
        QCoreApplication::processEvents();
        scroll->setFixedHeight(140);
        rows[2]->findChild<QPushButton*>(QStringLiteral("replicaDetailsToggle"))->click();
        QCoreApplication::processEvents();
        auto* bar = scroll->verticalScrollBar();
        auto* betaHeader = rows[2]->groupHeader();
        const int betaTop = betaHeader->mapTo(scroll->widget(), QPoint{}).y();
        bar->setValue(betaTop - betaHeader->height() / 2);
        QTRY_VERIFY(sticky->isVisible());
        QCOMPARE(sticky->text(), collapseButton->text());
        QCOMPARE(sticky->geometry().bottom() + 1, betaHeader->mapTo(scroll->viewport(), QPoint{}).y());
        bar->setValue(betaTop + 6);
        QTRY_COMPARE(sticky->text(), betaHeader->text());
        QCOMPARE(sticky->y(), 0);
        sticky->click();
        QVERIFY(rows[2]->collapsed());
        QVERIFY(!rows[0]->collapsed());
        bar->setValue(0);
        QTRY_VERIFY(!sticky->isVisible());
    }

    void replicaRowRenamesSwitchesAndListsPresets()
    {
        ReplicaRow row(1);
        auto* save = row.findChild<QPushButton*>(QStringLiteral("saveRegionPreset"));
        QVERIFY(save != nullptr);
        QCOMPARE(save->text(), QStringLiteral("保存为新区域预设"));
        auto* presetCombo = row.findChild<QComboBox*>(QStringLiteral("currentRegionPreset"));
        QVERIFY(presetCombo != nullptr);
        QCOMPARE(presetCombo->itemText(0), QStringLiteral("自定义"));
        QCOMPARE(presetCombo->count(), 1);

        row.setRegionPresets({{QStringLiteral("总览"), QRect(120, 80, 640, 480), 1500}});
        QCOMPARE(presetCombo->count(), 2);
        QCOMPARE(presetCombo->itemText(1), QStringLiteral("总览"));

        row.setCurrentRegion(QRect(120, 80, 640, 480));
        QCOMPARE(presetCombo->currentIndex(), 1);
        row.setCurrentRegion(QRect(1, 1, 10, 10));
        QCOMPARE(presetCombo->currentIndex(), 0);
    }

    void regionPresetComboToleratesTinySizeDifference()
    {
        ReplicaRow row(1);
        auto* presetCombo = row.findChild<QComboBox*>(QStringLiteral("currentRegionPreset"));
        QVERIFY(presetCombo != nullptr);
        row.setRegionPresets({{QStringLiteral("总览"), QRect(120, 80, 640, 480), 1500}});

        row.setCurrentRegion(QRect(120, 80, 639, 480));
        QCOMPARE(presetCombo->currentIndex(), 1);
        row.setCurrentRegion(QRect(121, 80, 640, 479));
        QCOMPARE(presetCombo->currentIndex(), 1);
        row.setCurrentRegion(QRect(120, 80, 635, 480));
        QCOMPARE(presetCombo->currentIndex(), 0);
    }

    void regionPresetComboAppliesSelectedPresetToReplica()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.regionPresets.append({QStringLiteral("总览"), QRect(120, 80, 640, 480), 1500});
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        auto* window = manager.createReplica();
        auto* row = manager.replicaRows().first();
        auto* combo = row->findChild<QComboBox*>(QStringLiteral("currentRegionPreset"));
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->count(), 2);
        QCOMPARE(combo->itemText(1), QStringLiteral("总览"));

        window->selectSource(WindowInfo{123, QStringLiteral("EVE Online - Alpha")});
        QMetaObject::invokeMethod(combo, "activated", Qt::DirectConnection, Q_ARG(int, 1));
        QCoreApplication::processEvents();

        QVERIFY(window->capturedRegion().has_value());
        QCOMPARE(*window->capturedRegion(), QRect(120, 80, 640, 480));
        QCOMPARE(window->statisticsIntervalMs(), 1500);
        QCOMPARE(combo->currentIndex(), 1);
    }

    void explicitCustomRegionSurvivesRefreshRestartAndPresetLoad()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        RegionPreset preset{"Area", QRect(20, 30, 180, 80), 1500};
        preset.displayMargins = QMargins(5, 6, 7, 8);
        config.regionPresets = {preset};
        ReplicaConfig replica;
        replica.capturedRegion = preset.region;
        config.replicas = {replica};
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        NativeGateway gateway(functions());
        {
            MainWindow manager(gateway, directory.path());
            QCOMPARE(manager.replicaRows().size(), 1);
            auto* row = manager.replicaRows().first();
            auto* window = manager.replicaWindows().first();
            auto* combo = row->findChild<QComboBox*>(QStringLiteral("currentRegionPreset"));
            auto* presets = manager.findChild<RegionPresetController*>();
            auto* home = manager.findChild<HomePage*>();
            QVERIFY(combo && presets && home);
            // An unassigned legacy rectangle can still match a preset.
            QCOMPARE(row->currentRegionPresetId(), preset.id);
            QCOMPARE(window->displaySourceRegion(), preset.region.marginsAdded(preset.displayMargins));
            emit combo->activated(0);
            QCOMPARE(window->displaySourceRegion(), preset.region);
            emit presets->presetsChanged();
            QCOMPARE(combo->currentIndex(), 0);
            emit row->regionEditRequested(preset.region.translated(1, 0));
            QCOMPARE(combo->currentIndex(), 0);
            emit row->regionEditRequested(preset.region);
            emit home->savePresetRequested(1);
            manager.close();
        }
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.replicas.size(), 1);
        QVERIFY(config.replicas.first().customRegion);
        QVERIFY(config.replicas.first().regionPresetId.isEmpty());
        QVERIFY(config.replicas.first().regionPresetName.isEmpty());
        QCOMPARE(config.presets[1].replicas.size(), 1);
        QVERIFY(config.presets[1].replicas.first().customRegion);
        {
            MainWindow manager(gateway, directory.path());
            QCOMPARE(manager.replicaRows().size(), 1);
            QVERIFY(manager.replicaRows().first()->currentRegionPresetId().isEmpty());
            QCOMPARE(manager.replicaWindows().first()->displaySourceRegion(), preset.region);
            manager.replicaWindows().first()->applyRegionPreset(preset);
            QCOMPARE(manager.replicaRows().first()->currentRegionPresetId(), preset.id);
            auto* home = manager.findChild<HomePage*>();
            QVERIFY(home);
            emit home->loadPresetRequested(1);
            QCOMPARE(manager.replicaRows().size(), 1);
            auto* row = manager.replicaRows().first();
            auto* combo = row->findChild<QComboBox*>(QStringLiteral("currentRegionPreset"));
            QVERIFY(combo);
            QCOMPARE(combo->currentIndex(), 0);
            emit combo->activated(1);
            QCOMPARE(row->currentRegionPresetId(), preset.id);
            QCOMPARE(manager.replicaWindows().first()->displaySourceRegion(),
                     preset.region.marginsAdded(preset.displayMargins));
            manager.close();
        }
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.replicas.size(), 1);
        QVERIFY(!config.replicas.first().customRegion);
        QCOMPARE(config.replicas.first().regionPresetId, preset.id);
    }

    void choosingCustomBeforeAnyPresetMatchesStillPersistsTheChoice()
    {
        ReplicaRow row(1);
        const RegionPreset preset{"Later", QRect(20, 30, 180, 80)};
        row.setCurrentRegion(preset.region);
        auto* combo = row.findChild<QComboBox*>(QStringLiteral("currentRegionPreset"));
        QVERIFY(combo);
        QSignalSpy changed(&row, &ReplicaRow::regionPresetChanged);
        emit combo->activated(0);
        emit combo->activated(0);
        QCOMPARE(changed.count(), 1);
        row.setRegionPresets({preset});
        QCOMPARE(combo->currentIndex(), 0);
        ReplicaConfig saved;
        row.writeRegionPreset(saved);
        QVERIFY(saved.customRegion);
    }

    void customRegionSurvivesDormantRestoreAndPresetEdits()
    {
        const auto restoreSources = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockWindowCount = count;
            mockWindows[0] = source;
        });
        mockWindowCount = 0;
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        config.restoreWindowsWithGame = true;
        RegionPreset preset{"Area", QRect(20, 30, 180, 80)};
        preset.displayMargins = QMargins(5, 6, 7, 8);
        preset.colorTolerances = {{QStringLiteral("红色"), 3}};
        config.regionPresets = {preset};
        ReplicaConfig replica;
        replica.sourceTitle = "EVE - A";
        replica.capturedRegion = preset.region;
        replica.customRegion = true;
        config.replicas = {replica};
        const auto regionId = logicRegionPresetId(preset);
        ColorRule rule;
        rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), ">=1", -1, regionId}};
        config.colorRules = {rule};
        LogicBindingConfig binding;
        binding.ruleNumber = rule.number;
        binding.sourceTitle = replica.sourceTitle;
        binding.windowIds.insert(regionId, replica.id);
        config.logicBindings = {binding};
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        QVERIFY(manager.replicaRows().isEmpty());
        setMockWindow(0, 123, L"EVE - A");
        mockWindowCount = 1;
        auto* page = manager.findChild<LogicListPage*>();
        QVERIFY(page);
        emit page->refreshRequested();
        QTRY_COMPARE_WITH_TIMEOUT(manager.replicaRows().size(), 1, 6500);
        QVERIFY(manager.replicaRows().first()->currentRegionPresetId().isEmpty());
        auto* window = manager.replicaWindows().first();
        QCOMPARE(window->displaySourceRegion(), preset.region.marginsAdded(preset.displayMargins));
        QCOMPARE(window->statisticsColors(), preset.colorTolerances);
        auto* capture = manager.findChild<RegionCaptureController*>();
        QVERIFY(capture);
        emit capture->regionsAccepted(preset, preset.region.translated(40, 0), preset.displayMargins);
        QCOMPARE(window->capturedRegion(), std::optional<QRect>(preset.region));
        emit page->removeRequested(binding.id);
        QCOMPARE(window->displaySourceRegion(), preset.region);
        QCOMPARE(window->statisticsColors(), config.colorTolerances);
        QVERIFY(manager.replicaRows().first()->currentRegionPresetId().isEmpty());
        manager.close();
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.replicas.size(), 1);
        QVERIFY(config.replicas.first().customRegion);
        QCOMPARE(config.replicas.first().capturedRegion, preset.region);
    }

    void deletedRegionDoesNotRebindUntilExplicitSelection()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        const QRect region(20, 30, 180, 80);
        const RegionPreset removed{"Area", region};
        RegionPreset replacement{"Area", region};
        replacement.displayMargins = QMargins(5, 6, 7, 8);
        QVERIFY(removed.id != replacement.id);
        ReplicaConfig replica;
        replica.id = "keep-window";
        replica.capturedRegion = region;
        replica.regionPresetId = removed.id;
        replica.regionPresetName = removed.name;
        AppConfig config;
        config.regionPresets = {replacement};
        config.replicas = {replica};
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        NativeGateway gateway(functions());
        {
            MainWindow manager(gateway, directory.path());
            QCOMPARE(manager.replicaRows().size(), 1);
            auto* row = manager.replicaRows().first();
            auto* combo = row->findChild<QComboBox*>(QStringLiteral("currentRegionPreset"));
            QVERIFY(combo);
            QCOMPARE(row->currentRegionPresetId(), removed.id);
            QCOMPARE(row->currentRegionPresetName(), removed.name);
            QVERIFY(combo->currentText().contains(QStringLiteral("已删除")));
            QCOMPARE(manager.replicaWindows().first()->displaySourceRegion(), region);
            const int index = combo->findData(replacement.id);
            QVERIFY(index > 0);
            combo->setCurrentIndex(index);
            QVERIFY(QMetaObject::invokeMethod(combo, "activated", Qt::DirectConnection, Q_ARG(int, index)));
            QCOMPARE(row->currentRegionPresetId(), replacement.id);
            QCOMPARE(manager.replicaWindows().first()->displaySourceRegion(),
                     region.marginsAdded(replacement.displayMargins));
            manager.close();
        }
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.replicas.size(), 1);
        QCOMPARE(config.replicas.first().id, replica.id);
        QCOMPARE(config.replicas.first().regionPresetId, replacement.id);
    }

    void regionEditsUpdateOnlySelectedPresetAndSurviveRestart()
    {
        const auto restoreSources = qScopeGuard([count = mockWindowCount, source = mockWindows[0]] {
            mockWindowCount = count;
            mockWindows[0] = source;
        });
        setMockWindow(0, 123, L"EVE - Alpha");
        mockWindowCount = 1;
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        const QRect monitor(100, 80, 200, 100);
        AppConfig config;
        config.regionPresets = {{QStringLiteral("原图"), monitor}, {QStringLiteral("扩展"), monitor}};
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        NativeGateway gateway(functions());
        const QMargins margins(30, 50, 70, 50);
        const QRect revised(110, 90, 180, 80);
        {
            MainWindow manager(gateway, directory.path());
            auto* window = manager.createReplica();
            window->selectSource({123, QStringLiteral("EVE - Alpha")});
            window->applyRegionPreset(config.regionPresets.last());
            window->setStatisticsInterval(3500);
            QSignalSpy invalidated(window, &ReplicaWindow::pixelStatisticsUnavailable);
            auto* capture = manager.findChild<RegionCaptureController*>();
            QVERIFY(capture);
            emit capture->regionsAccepted(config.regionPresets.last(), monitor, margins);
            QCOMPARE(window->displaySourceRegion(), QRect(70, 30, 300, 200));
            QCOMPARE(window->capturedRegion(), std::optional<QRect>(monitor));
            QCOMPARE(window->statisticsIntervalMs(), 3500);
            QCOMPARE(invalidated.count(), 0);
            window->resizeToScalePercentage(100);
            QCOMPARE(window->size(), QSize(300, 200));
            AppConfig saved;
            QVERIFY2(store.load(saved, &error), qPrintable(error));
            QCOMPARE(saved.regionPresets.first().displayMargins, QMargins{});
            QCOMPARE(saved.regionPresets.last().displayMargins, margins);
            QCOMPARE(saved.replicas.first().regionPresetName, config.regionPresets.last().name);
            const auto before = saved.regionPresets.last();
            emit capture->regionsAccepted(before, revised, {});
            QCOMPARE(window->capturedRegion(), std::optional<QRect>(revised));
            QCOMPARE(window->displaySourceRegion(), revised);
            QCOMPARE(window->statisticsIntervalMs(), 3500);
            QVERIFY(invalidated.count() > 0);
            // A late confirmation using the previous coordinates must not overwrite the edit.
            emit capture->regionsAccepted(before, monitor, margins);
            QVERIFY2(store.load(saved, &error), qPrintable(error));
            QCOMPARE(saved.regionPresets.first().region, monitor);
            QCOMPARE(saved.regionPresets.last().region, revised);
            QCOMPARE(saved.replicas.first().capturedRegion, revised);
            QCOMPARE(saved.replicas.first().regionPresetName, before.name);
            manager.close();
        }
        {
            MainWindow manager(gateway, directory.path());
            QCOMPARE(manager.replicaWindows().size(), 1);
            auto* window = manager.replicaWindows().first();
            QCOMPARE(window->displaySourceRegion(), revised);
            auto* table = manager.findChild<QTableWidget*>(QStringLiteral("regionPresetTable"));
            QVERIFY(table);
            QCOMPARE(table->item(1, 1)->text().toInt(), revised.x());
            QCOMPARE(window->capturedRegion(), std::optional<QRect>(revised));
            AppConfig saved;
            QVERIFY2(store.load(saved, &error), qPrintable(error));
            QCOMPARE(saved.regionPresets.last().displayMargins, QMargins{});
            QCOMPARE(saved.regionPresets.last().region, revised);
        }
    }

    void cachedReplicasRestoreOnStartup()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.colorRules.append({
            1, QStringLiteral("红"), QStringLiteral("红色"), QStringLiteral(">=2"),
            TriggerFeedback::None, QString{}, PostTriggerAction::Loop});
        config.colorRules.append({
            2, QStringLiteral("蓝"), QStringLiteral("白色"), QStringLiteral(">=1"),
            TriggerFeedback::None, QString{}, PostTriggerAction::Loop});
        config.replicas.append({
            QStringLiteral("EVE Online - Alpha"),
            QRect(120, 80, 640, 480),
            1500,
            {1, 2},
            true,
            2,
            true,
            false,
            QPoint(300, 200),
            QSize(720, 480),
            QColor(255, 0, 0),
            QColor(0, 0, 255),
        });
        config.replicas.append({
            QStringLiteral("EVE - MysteriousmanA"),
            QRect{},
            500,
            {2, 0},
            true,
            1,
            false,
            false,
            QPoint(100, 100),
            QSize(360, 240),
            QColor(46, 204, 64),
            QColor(41, 121, 255),
        });
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        QCoreApplication::processEvents();

        QCOMPARE(manager.activeReplicaCount(), std::size_t{2}); // Migrated logic reuses the cached windows.
        QCOMPARE(manager.replicaRows().size(), 2);

        ReplicaWindow* first = nullptr;
        ReplicaWindow* second = nullptr;
        ReplicaRow* firstRow = nullptr;
        ReplicaRow* secondRow = nullptr;
        for (auto* window : manager.replicaWindows()) {
            if (window->replicaId() == 1) {
                first = window;
            } else if (window->replicaId() == 2) {
                second = window;
            }
        }
        for (auto* row : manager.replicaRows()) {
            if (row->replicaId() == 1) {
                firstRow = row;
            } else if (row->replicaId() == 2) {
                secondRow = row;
            }
        }
        QVERIFY(first != nullptr && second != nullptr);
        QVERIFY(firstRow != nullptr && secondRow != nullptr);

        QCOMPARE(first->statisticsIntervalMs(), 1500);
        QVERIFY(!first->colorLogicEnabled());
        QCOMPARE(first->activeColorLogicSlot(), 1);
        QVERIFY(firstRow->visibilityChecked());
        QCOMPARE(first->pos(), QPoint(300, 200));
        QCOMPARE(first->size(), QSize(720, 480));
        QCOMPARE(first->colorLogicSlotRule(1), 0);
        QCOMPARE(first->colorLogicSlotRule(2), 0);
        QCOMPARE(firstRow->findChild<QLabel*>(QStringLiteral("colorLogicSummary"))->text(),
            QString{}); // Definitions now refer to presets, not ordinary windows.

        QCOMPARE(second->statisticsIntervalMs(), 1500);
        QVERIFY(!secondRow->visibilityChecked());
        QCOMPARE(second->pos(), QPoint(100, 100));
        QCOMPARE(second->size(), QSize(360, 240));
        QCOMPARE(second->colorLogicSlotRule(1), 0);
        QCOMPARE(second->colorLogicSlotRule(2), 0);
    }

    void cachedLogicBatchRestoresWithoutDuplicates()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        AppConfig config;
        config.restoreWindowsWithGame = true;
        config.regionPresets = {{QStringLiteral("batch-region"), QRect(0, 0, 2, 1)}};
        const auto presetId = logicRegionPresetId(config.regionPresets.first());
        ColorRule rule; rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, presetId}};
        config.colorRules = {rule};
        for (int index = 0; index < 2; ++index) {
            ReplicaConfig replica;
            replica.id = QStringLiteral("cached-%1").arg(index);
            replica.sourceTitle = index == 0 ? QStringLiteral("EVE - A") : QStringLiteral("EVE - B");
            replica.capturedRegion = QRect(0, 0, 1, 1);
            replica.position = QPoint(210 + index * 200, 220);
            replica.size = QSize(180, 90);
            config.replicas.append(replica);
            LogicBindingConfig binding; binding.ruleNumber = 1;
            binding.sourceTitle = replica.sourceTitle;
            binding.windowIds.insert(presetId, replica.id);
            config.logicBindings.append(binding);
        }
        config.presets[0].hasConfig = true;
        config.presets[0].replicas = config.replicas;
        JsonConfigStore store(directory.path());
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        mockWindowCount = 0;
        const auto reset = qScopeGuard([] { mockWindowCount = 0; });
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        QCOMPARE(manager.activeReplicaCount(), std::size_t{0});
        setMockWindow(0, 123, L"EVE - A");
        setMockWindow(1, 456, L"EVE - B");
        mockWindowCount = 2;
        auto* page = manager.findChild<LogicListPage*>(); QVERIFY(page);
        emit page->refreshRequested();
        QTRY_COMPARE(manager.activeReplicaCount(), std::size_t{2});
        auto* runtime = manager.findChild<LogicBindingRuntime*>(); QVERIFY(runtime);
        for (int reload = 0; reload < 3; ++reload) {
            QVERIFY(QMetaObject::invokeMethod(manager.findChild<HomePage*>(), "loadPresetRequested",
                Qt::DirectConnection, Q_ARG(int, 0)));
            emit page->refreshRequested();
            QCoreApplication::processEvents();
            QCOMPARE(manager.activeReplicaCount(), std::size_t{2});
            QCOMPARE(manager.replicaRows().size(), 2);
            for (const auto& binding : config.logicBindings) {
                QCOMPARE(runtime->windowsForBinding(binding.id).size(), 1);
            }
            for (auto* window : manager.replicaWindows()) {
                const auto index = window->source()->title == QStringLiteral("EVE - A") ? 0 : 1;
                QCOMPARE(window->pos(), config.replicas.at(index).position);
                QCOMPARE(window->capturedRegion(), std::optional<QRect>(QRect(0, 0, 1, 1)));
            }
        }
        manager.close();
        AppConfig saved;
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        QCOMPARE(saved.replicas.size(), 2);
        for (int index = 0; index < 2; ++index) {
            QCOMPARE(saved.logicBindings.at(index).windowIds, config.logicBindings.at(index).windowIds);
        }
    }

    void loadingPresetDisablesLogicAndDoesNotAddItsWindows()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        AppConfig config;
        ReplicaConfig saved;
        saved.id = QStringLiteral("preset-window");
        saved.sourceTitle = QStringLiteral("EVE - A");
        saved.capturedRegion = QRect(0, 0, 1, 1);
        config.presets[0].hasConfig = true;
        config.presets[0].replicas = {saved};
        config.regionPresets = {{QStringLiteral("extra-region"), QRect(2, 0, 2, 1)}};
        const auto regionId = logicRegionPresetId(config.regionPresets.first());
        ColorRule rule; rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, regionId}};
        config.colorRules = {rule};
        LogicBindingConfig binding; binding.ruleNumber = 1; binding.sourceTitle = saved.sourceTitle;
        config.logicBindings = {binding};
        // A legacy preset has windows but no per-preset logic state yet.
        ReplicaConfig legacyLogicWindow;
        legacyLogicWindow.id = QStringLiteral("legacy-logic-window");
        legacyLogicWindow.sourceTitle = saved.sourceTitle;
        legacyLogicWindow.capturedRegion = config.regionPresets.first().region;
        config.presets[1].hasConfig = true;
        config.presets[1].replicas = {saved, legacyLogicWindow};
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 123, L"EVE - A"); mockWindowCount = 1;
        const auto reset = qScopeGuard([] { mockWindowCount = 0; });
        NativeGateway gateway(functions());
        {
            MainWindow manager(gateway, directory.path());
            auto* page = manager.findChild<LogicListPage*>(); QVERIFY(page);
            auto* runtime = manager.findChild<LogicBindingRuntime*>(); QVERIFY(runtime);
            auto* home = manager.findChild<HomePage*>(); QVERIFY(home);
            QCoreApplication::processEvents();
            QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
            QVERIFY(runtime->windowsForBinding(binding.id).isEmpty());
            // Use the real read buttons: the previous preset's disabled flag
            // must not prevent a complete legacy preset from enabling its logic.
            auto* completePreset = home->findChild<QPushButton*>(QStringLiteral("loadPreset2"));
            auto* incompletePreset = home->findChild<QPushButton*>(QStringLiteral("loadPreset1"));
            QVERIFY(completePreset); QVERIFY(incompletePreset);
            for (int cycle = 0; cycle < 2; ++cycle) {
                completePreset->click();
                QCoreApplication::processEvents();
                QCOMPARE(manager.activeReplicaCount(), std::size_t{2});
                QCOMPARE(runtime->windowsForBinding(binding.id).size(), 1);
                auto* table = page->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
                QVERIFY(table);
                auto* check = qobject_cast<QCheckBox*>(table->cellWidget(logicDataRow(table, 0), 0));
                QVERIFY(check); QVERIFY(check->isChecked());
                incompletePreset->click();
                QCoreApplication::processEvents();
                QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
                QVERIFY(runtime->windowsForBinding(binding.id).isEmpty());
                table = page->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
                check = qobject_cast<QCheckBox*>(table->cellWidget(logicDataRow(table, 0), 0));
                QVERIFY(check); QVERIFY(!check->isChecked());
            }
            // Explicitly enabling a binding can still create its missing window.
            emit page->enabledChanged(binding.id, true);
            QCoreApplication::processEvents();
            QCOMPARE(manager.activeReplicaCount(), std::size_t{2});
            QCOMPARE(runtime->windowsForBinding(binding.id).size(), 1);
            emit home->savePresetRequested(1);
            emit home->loadPresetRequested(0);
            emit page->refreshRequested();
            QCoreApplication::processEvents();
            QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
            QVERIFY(runtime->windowsForBinding(binding.id).isEmpty());
            QCOMPARE(manager.replicaWindows().first()->capturedRegion(), std::optional<QRect>(saved.capturedRegion));
            auto* table = page->findChild<QTableWidget*>(QStringLiteral("logicBindingTable"));
            QVERIFY(table);
            auto* check = qobject_cast<QCheckBox*>(table->cellWidget(logicDataRow(table, 0), 0));
            QVERIFY(check); QVERIFY(!check->isChecked());
            // The second snapshot owns all required windows and keeps logic alive.
            emit home->loadPresetRequested(1);
            QCoreApplication::processEvents();
            QCOMPARE(manager.activeReplicaCount(), std::size_t{2});
            QCOMPARE(runtime->windowsForBinding(binding.id).size(), 1);
            emit home->loadPresetRequested(0);
            QCoreApplication::processEvents();
            QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
            QVERIFY(runtime->windowsForBinding(binding.id).isEmpty());
            manager.close();
        }
        AppConfig persisted; QVERIFY2(store.load(persisted, &error), qPrintable(error));
        QCOMPARE(persisted.replicas.size(), 1);
        QVERIFY(!persisted.logicBindings.first().enabled);
        QCOMPARE(persisted.logicBindings.first().id, binding.id);
        QCOMPARE(persisted.colorRules.size(), 1);
    }

    void createdReplicasPersistAndRestore()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        {
            NativeGateway gateway(functions());
            MainWindow manager(gateway, path);
            manager.show();
            auto* window = manager.createReplica();
            auto* row = manager.replicaRows().first();
            auto* interval = row->findChild<QComboBox*>(QStringLiteral("statisticsInterval"));
            QVERIFY(interval != nullptr);
            interval->setCurrentIndex(interval->findData(1500));
            window->resize(720, 480);
            window->move(300, 200);
            QCoreApplication::processEvents();
            manager.close();
            QCoreApplication::processEvents();
        }
        {
            NativeGateway gateway(functions());
            MainWindow manager(gateway, path);
            manager.show();
            QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
            auto* window = manager.replicaWindows().first();
            QCOMPARE(window->statisticsIntervalMs(), 1500);
            auto* restoredInterval = manager.replicaRows().first()->findChild<QComboBox*>(
                QStringLiteral("statisticsInterval"));
            QVERIFY(restoredInterval != nullptr);
            QCOMPARE(restoredInterval->currentData().toInt(), 1500);
            QCOMPARE(window->pos(), QPoint(300, 200));
            QCOMPARE(window->size(), QSize(720, 480));
        }
    }

    void sizeLockOnlyProtectsExistingReplicas()
    {
        const auto zoomsOnWheel = [](ReplicaWindow* window) {
            const QSize original = window->size();
            const QPoint center = window->rect().center();
            QWheelEvent wheel(center, window->mapToGlobal(center), QPoint(), QPoint(0, 120),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(window, &wheel);
            return window->size() != original;
        };
        const QString path = freshConfigPath();
        NativeGateway gateway(functions());
        {
            MainWindow manager(gateway, path);
            auto* existing = manager.createReplica();
            auto* lock = manager.findChild<QCheckBox*>(QStringLiteral("lockReplicaSize"));
            QVERIFY(lock != nullptr);
            QCOMPARE(lock->text(), QStringLiteral("锁定已有小窗尺寸"));
            lock->setChecked(true);
            QVERIFY(!zoomsOnWheel(existing));

            auto* created = manager.createReplica();
            auto* copied = manager.duplicateReplica(existing->replicaId());
            QVERIFY(copied != nullptr);
            QVERIFY(zoomsOnWheel(created));
            QVERIFY(zoomsOnWheel(copied));
            QVERIFY(!zoomsOnWheel(existing));
            manager.close();
            QCoreApplication::processEvents();
        }
        {
            MainWindow manager(gateway, path);
            auto* lock = manager.findChild<QCheckBox*>(QStringLiteral("lockReplicaSize"));
            QVERIFY(lock != nullptr);
            QVERIFY(lock->isChecked());
            const auto windows = manager.replicaWindows();
            QCOMPARE(windows.size(), 3);
            QVERIFY(!zoomsOnWheel(windows[0]));
            QVERIFY(zoomsOnWheel(windows[1]));
            QVERIFY(zoomsOnWheel(windows[2]));

            lock->setChecked(false);
            QVERIFY(zoomsOnWheel(windows[0]));
            lock->setChecked(true);
            for (auto* window : windows) {
                QVERIFY(!zoomsOnWheel(window));
            }
        }
    }

    void replicaListScrollsWithoutCompressingRows()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"))->setCurrentIndex(1);
        auto* scroll = manager.findChild<QScrollArea*>(QStringLiteral("replicaListScroll"));
        QVERIFY(scroll != nullptr);

        for (int index = 0; index < 10; ++index) {
            static_cast<void>(manager.createReplica());
        }
        QCoreApplication::processEvents();
        scroll->setFixedHeight(240);
        QCoreApplication::processEvents();

        QVERIFY(scroll->verticalScrollBar()->maximum() > 0);
        for (auto* row : manager.replicaRows()) {
            QVERIFY(row->height() >= row->sizeHint().height());
        }
    }

    void replicaListWheelOverComboScrollsPageWithoutChangingSelection()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        auto* tabs = manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
        QVERIFY(tabs != nullptr);
        tabs->setCurrentIndex(1);
        for (int index = 0; index < 10; ++index) {
            static_cast<void>(manager.createReplica());
        }
        QCoreApplication::processEvents();

        auto* scroll = manager.findChild<QScrollArea*>(QStringLiteral("replicaListScroll"));
        QVERIFY(scroll != nullptr);
        scroll->setFixedHeight(290);
        QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);

        auto* row = manager.replicaRows().first();
        row->findChild<QPushButton*>(QStringLiteral("replicaDetailsToggle"))->click();
        row->setSourceOptions({
            WindowInfo{1, QStringLiteral("EVE - Alpha")},
            WindowInfo{2, QStringLiteral("EVE - Beta")},
        });
        row->setRegionPresets({
            RegionPreset{QStringLiteral("区域 1"), QRect(0, 0, 10, 10), 1000},
            RegionPreset{QStringLiteral("区域 2"), QRect(10, 10, 20, 20), 1500},
        });
        QCoreApplication::processEvents();

        const QList<QComboBox*> combos{
            row->findChild<QComboBox*>(QStringLiteral("sourceCombo")),
            row->findChild<QComboBox*>(QStringLiteral("currentRegionPreset")),
            row->findChild<QComboBox*>(QStringLiteral("statisticsInterval")),
        };
        for (auto* combo : combos) {
            QVERIFY(combo != nullptr);
            QVERIFY(combo->count() > 1);
            combo->setCurrentIndex(1);
        }

        scroll->verticalScrollBar()->setValue(0);
        for (auto* combo : combos) {
            const int selectedIndex = combo->currentIndex();
            const QPoint localPosition = combo->rect().center();
            QTest::wheelEvent(
                manager.windowHandle(),
                combo->mapTo(&manager, localPosition),
                QPoint(0, -120));

            QCOMPARE(combo->currentIndex(), selectedIndex);
        }
        QVERIFY(scroll->verticalScrollBar()->value() > 0);
    }

    void popupRevealsHiddenWindowWhileOthersKeepWhiteBorders()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.colorRules.append({1, QStringLiteral("红"), QStringLiteral("红色"), QStringLiteral(">=2"),
                                  TriggerFeedback::Popup, QString{}, PostTriggerAction::Loop});
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        mockCaptureWidth = 2;
        mockCaptureHeight = 1;
        mockCaptureColors = {qRgb(255, 0, 0), qRgb(255, 0, 0)};
        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        auto* triggered = manager.createReplica();
        auto* other = manager.createReplica();

        ReplicaRow* triggeredRow = nullptr;
        for (auto* row : manager.replicaRows()) {
            if (row->replicaId() == triggered->replicaId()) {
                triggeredRow = row;
            }
        }
        QVERIFY(triggeredRow != nullptr);
        auto* interval = triggeredRow->findChild<QComboBox*>(QStringLiteral("statisticsInterval"));
        auto* visibility = triggeredRow->findChild<QCheckBox*>(QStringLiteral("replicaVisibility"));
        QVERIFY(interval != nullptr && visibility != nullptr);
        bindGlobalRule(manager, triggered, config.colorRules.first());
        interval->setCurrentIndex(interval->findData(1500));
        triggered->selectSource(WindowInfo{123, QStringLiteral("EVE Online - Alpha")});
        other->selectSource(WindowInfo{123, QStringLiteral("EVE Online - Alpha")});
        visibility->setChecked(false);
        QVERIFY(!triggered->isVisible());

        QTRY_VERIFY_WITH_TIMEOUT(triggered->isVisible(), 2000);
        QCOMPARE(other->grab().toImage().pixelColor(1, 1), QColor(Qt::white));

        mockCaptureWidth = 0;
        mockCaptureHeight = 0;
        mockCaptureColors.clear();
    }

    void flashTurnsBordersWhiteAcrossRegionPresets()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.colorRules.append({1, QStringLiteral("红"), QStringLiteral("红色"), QStringLiteral(">=2"),
                                  TriggerFeedback::None, QString{}, PostTriggerAction::Loop});
        config.regionPresets.append({QStringLiteral("总览"), QRect(0, 0, 2, 1), 1000});
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        mockCaptureWidth = 2;
        mockCaptureHeight = 1;
        mockCaptureColors = {qRgb(255, 0, 0), qRgb(255, 0, 0)};
        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        auto* a1 = manager.createReplica();
        auto* a2 = manager.createReplica();
        auto* b = manager.createReplica();

        ReplicaRow* a1Row = nullptr;
        ReplicaRow* a2Row = nullptr;
        for (auto* row : manager.replicaRows()) {
            if (row->replicaId() == a1->replicaId()) {
                a1Row = row;
            }
            if (row->replicaId() == a2->replicaId()) {
                a2Row = row;
            }
        }
        QVERIFY(a1Row != nullptr && a2Row != nullptr);

        const WindowInfo source{123, QStringLiteral("EVE Online - Alpha")};
        a1->selectSource(source);
        a2->selectSource(source);
        b->selectSource(source);
        a1->applyRegionPreset(config.regionPresets.first());
        a2->applyRegionPreset(config.regionPresets.first());
        b->setCapturedRegion(QRect(3, 0, 1, 1));
        QCOMPARE(a1Row->currentRegionPresetName(), QStringLiteral("总览"));
        QCOMPARE(a2Row->currentRegionPresetName(), QStringLiteral("总览"));

        auto* interval = a1Row->findChild<QComboBox*>(QStringLiteral("statisticsInterval"));
        QVERIFY(interval != nullptr);
        interval->setCurrentIndex(interval->findData(1500));
        auto* runtime = manager.findChild<WindowColorLogicRuntime*>();
        const auto triggerId = runtime->idForTarget(a1->colorLogicTarget());
        auto triggerRule = config.colorRules.first();
        triggerRule.targetReplicaId = triggerId;
        triggerRule.windowConditions = {triggerRule.triggerCondition1};
        triggerRule.windowConditions.first().replicaId = triggerId;
        ColorRule steadyRule;
        steadyRule.number = 2;
        steadyRule.windowSwitches = {{runtime->idForTarget(b->colorLogicTarget()), QColor(Qt::blue), 0}};
        runtime->configure({triggerRule, steadyRule});
        QCOMPARE(b->grab().toImage().pixelColor(1, 1), QColor(Qt::blue));

        QTRY_VERIFY_WITH_TIMEOUT(a1->isFlashActive(), 2000);
        QCOMPARE(a2->grab().toImage().pixelColor(1, 1), QColor(Qt::white));
        QCOMPARE(b->grab().toImage().pixelColor(1, 1), QColor(Qt::white));

        mockCaptureWidth = 0;
        mockCaptureHeight = 0;
        mockCaptureColors.clear();
    }

    void flashKeepsBordersWhiteForIdenticalCustomRegions()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.colorRules.append({1, QStringLiteral("红"), QStringLiteral("红色"), QStringLiteral(">=2"),
                                  TriggerFeedback::None, QString{}, PostTriggerAction::Loop});
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        mockCaptureWidth = 2;
        mockCaptureHeight = 1;
        mockCaptureColors = {qRgb(255, 0, 0), qRgb(255, 0, 0)};
        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        auto* first = manager.createReplica();
        auto* second = manager.createReplica();
        auto* other = manager.createReplica();

        ReplicaRow* firstRow = nullptr;
        for (auto* row : manager.replicaRows()) {
            if (row->replicaId() == first->replicaId()) {
                firstRow = row;
            }
        }
        QVERIFY(firstRow != nullptr);

        const WindowInfo source{123, QStringLiteral("EVE Online - Alpha")};
        first->selectSource(source);
        second->selectSource(source);
        other->selectSource(source);
        first->setCapturedRegion(QRect(0, 0, 2, 1));
        second->setCapturedRegion(QRect(0, 0, 2, 1));
        other->setCapturedRegion(QRect(0, 0, 1, 1));
        QVERIFY(firstRow->currentRegionPresetName().isEmpty());

        auto* interval = firstRow->findChild<QComboBox*>(QStringLiteral("statisticsInterval"));
        QVERIFY(interval != nullptr);
        bindGlobalRule(manager, first, config.colorRules.first());
        interval->setCurrentIndex(interval->findData(1500));

        QTRY_VERIFY_WITH_TIMEOUT(first->isFlashActive(), 2000);
        QCOMPARE(second->grab().toImage().pixelColor(1, 1), QColor(Qt::white));
        QCOMPARE(other->grab().toImage().pixelColor(1, 1), QColor(255, 255, 255));

        mockCaptureWidth = 0;
        mockCaptureHeight = 0;
        mockCaptureColors.clear();
    }

    void homePageOffersThreePresetBars()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        for (int slot = 1; slot <= 3; ++slot) {
            QVERIFY(manager.findChild<QRadioButton*>(
                        QStringLiteral("presetDefault%1").arg(slot)) != nullptr);
            QVERIFY(manager.findChild<QPushButton*>(
                        QStringLiteral("renamePreset%1").arg(slot)) != nullptr);
            QVERIFY(manager.findChild<QPushButton*>(
                        QStringLiteral("savePreset%1").arg(slot)) != nullptr);
            QVERIFY(manager.findChild<QPushButton*>(
                        QStringLiteral("loadPreset%1").arg(slot)) != nullptr);
            QVERIFY(manager.findChild<QPushButton*>(
                        QStringLiteral("deletePreset%1").arg(slot)) != nullptr);
        }
    }

    void closeAllButtonClosesEveryReplica()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        static_cast<void>(manager.createReplica());
        static_cast<void>(manager.createReplica());
        static_cast<void>(manager.createReplica());
        auto* closeAll = manager.findChild<QPushButton*>(QStringLiteral("closeAllButton"));
        QVERIFY(closeAll != nullptr);
        QCOMPARE(manager.activeReplicaCount(), std::size_t{3});

        QTimer::singleShot(0, &manager, [] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if (auto* yes = box->button(QMessageBox::Yes)) {
                    yes->click();
                }
            }
        });
        QTest::mouseClick(closeAll, Qt::LeftButton);
        QTRY_COMPARE_WITH_TIMEOUT(manager.activeReplicaCount(), std::size_t{0}, 2000);
        QVERIFY(manager.registry().isEmpty());
        QVERIFY(manager.services_.replicas.ids().isEmpty());
        QTRY_VERIFY(manager.findChildren<ReplicaRow*>().isEmpty());
    }

    void desktopPetModesHideAndRestoreWindowsAndPartitionLines()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        auto* page = manager.findChild<DesktopPetPage*>();
        auto* partition = manager.findChild<PagePartitionPage*>();
        QVERIFY(page && partition);
        PagePartitionConfig lines;
        lines.lines = {{QStringLiteral("mode-test"), QPoint(50, 50), QPoint(150, 50)}};
        partition->setPartitionConfig(lines);
        const auto visibleLines = [] {
            int count = 0;
            for (auto* widget : QApplication::topLevelWidgets()) {
                if (widget->objectName() == QStringLiteral("pagePartitionOverlay") && widget->isVisible()) { ++count; }
            }
            return count;
        };
        auto* visible = manager.createReplica();
        auto* hidden = manager.createReplica();
        manager.replicaRows().last()->findChild<QCheckBox*>(QStringLiteral("replicaVisibility"))->setChecked(false);
        QVERIFY(visible->isVisible());
        QVERIFY(!hidden->isVisible());
        QVERIFY(visibleLines() > 0);
        page->setMode(DesktopPetMode::Fish);
        QVERIFY(!visible->isVisible());
        QCOMPARE(visibleLines(), 0);
        QVERIFY(partition->partitionConfig().visible);
        auto* createdWhileHidden = manager.createReplica();
        QVERIFY(!createdWhileHidden->isVisible());
        page->setMode(DesktopPetMode::DoNotDisturb);
        QVERIFY(!visible->isVisible());
        QCOMPARE(visibleLines(), 0);
        page->setMode(DesktopPetMode::Resident);
        QVERIFY(visible->isVisible());
        QVERIFY(createdWhileHidden->isVisible());
        QVERIFY(!hidden->isVisible());
        QVERIFY(visibleLines() > 0);
        QVERIFY(manager.replicaRows().first()->visibilityChecked());
    }

    void customModeRestoresHiddenRulesAndKeepsManualVisibilityPreferences()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DesktopPetModes modes;
        auto hidden = DesktopPetMode::Resident;
        hidden.id = QStringLiteral("background");
        hidden.name = QStringLiteral("后台检测");
        hidden.showReplicas = false;
        hidden.allowJump = false;
        auto visible = DesktopPetMode::Fish;
        visible.id = QStringLiteral("watch");
        visible.name = QStringLiteral("显示并提醒");
        visible.showReplicas = true;
        visible.notifyAstrBot = true;
        modes.modes.append(hidden);
        modes.modes.append(visible);
        QVERIFY(DesktopPetSettingsStore(directory.path()).save(QJsonObject{
            {QStringLiteral("mode"), hidden.id}, {QStringLiteral("modes"), modes.toJson()}}));
        AppConfig config;
        ReplicaConfig replica;
        replica.sourceTitle = QStringLiteral("EVE - Alpha");
        config.replicas = {replica};
        QVERIFY(JsonConfigStore(directory.path()).save(config));
        setMockWindow(0, 123, L"EVE - Alpha");
        mockWindowCount = 1;
        const auto reset = qScopeGuard([] { mockWindowCount = 0; });
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* page = manager.findChild<DesktopPetPage*>();
        QVERIFY(page);
        QCOMPARE(page->mode(), hidden);
        QCOMPARE(manager.replicaWindows().size(), 1);
        auto* window = manager.replicaWindows().first();
        QVERIFY(!window->isVisible());
        QVERIFY(!window->automaticActivationEnabled());
        QVERIFY(manager.replicaRows().first()->visibilityChecked());

        auto* runtime = manager.findChild<WindowColorLogicRuntime*>();
        QVERIFY(runtime);
        ColorRule first;
        first.number = 1;
        first.targetReplicaId = replica.id;
        first.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, replica.id}};
        first.triggerFeedback = TriggerFeedback::Popup;
        first.postTriggerAction = PostTriggerAction::Jump;
        first.jumpToRule = 2;
        auto second = first;
        second.number = 2;
        second.enabled = false;
        second.postTriggerAction = PostTriggerAction::ReverseWait;
        runtime->configure({first, second});
        runtime->attach(replica.id, window->colorLogicTarget());
        QSignalSpy triggered(window, &ReplicaWindow::colorLogicTriggered);
        QSignalSpy notified(window, &ReplicaWindow::colorLogicNotificationRequested);
        emit window->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(triggered.size(), 1);
        QVERIFY(!window->isVisible());
        QVERIFY(runtime->engine_.ruleActive(2));

        page->setMode(visible);
        QVERIFY(window->isVisible());
        QVERIFY(!window->automaticActivationEnabled());
        emit window->colorStatisticsChanged({10, 2, 0});
        QCOMPARE(notified.size(), 1);
        QCOMPARE(notified.first().first().toInt(), 2);
        QCOMPARE(triggered.size(), 1);
        page->setMode(DesktopPetMode::Resident);
        QVERIFY(window->automaticActivationEnabled());
        auto* global = manager.findChild<QCheckBox*>(QStringLiteral("activateSourceOnColorLogicTrigger"));
        QVERIFY(global);
        global->setChecked(false);
        page->setMode(hidden);
        page->setMode(DesktopPetMode::Resident);
        QVERIFY(!window->automaticActivationEnabled());
        QVERIFY(window->isVisible());
        manager.close();
    }

    void persistedDoNotDisturbModeAppliesAtStartup()
    {
        QTemporaryDir directory;
        DesktopPetSettingsStore petStore(directory.path());
        QVERIFY(petStore.save(QJsonObject{{QStringLiteral("mode"), QStringLiteral("doNotDisturb")}}));
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* page = manager.findChild<DesktopPetPage*>();
        QCOMPARE(page->mode(), DesktopPetMode::DoNotDisturb);
        auto* window = manager.createReplica();
        QVERIFY(!window->isVisible());
        page->setMode(DesktopPetMode::Resident);
        QVERIFY(window->isVisible());
    }

    void petStopSoftwareClosesEveryReplicaDespiteTray()
    {
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        AppConfig config;
        config.keepInTray = true;
        QVERIFY(store.save(config));
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        manager.show();
        static_cast<void>(manager.createReplica());
        auto* page = manager.findChild<DesktopPetPage*>();
        page->setMode(DesktopPetMode::DoNotDisturb);
        FloatingPetWindow* pet = nullptr;
        for (auto* widget : QApplication::topLevelWidgets()) {
            if (auto* candidate = qobject_cast<FloatingPetWindow*>(widget)) { pet = candidate; }
        }
        QVERIFY(pet);
        std::unique_ptr<QMenu> menu(pet->buildContextMenu());
        menu->findChild<QAction*>(QStringLiteral("desktopPetStopSoftware"))->trigger();
        QTRY_COMPARE(manager.activeReplicaCount(), std::size_t{0});
        QVERIFY(!manager.isVisible());
        const auto saved = DesktopPetSettingsStore(directory.path()).load();
        QCOMPARE(saved.settings.value(QStringLiteral("mode")).toString(), QStringLiteral("doNotDisturb"));
    }

    void forceQuitDuringBlockedCapture_data()
    {
        QTest::addColumn<bool>("startNormalQuit");
        QTest::newRow("direct") << false;
        QTest::newRow("while-closing") << true;
    }

    void forceQuitDuringBlockedCapture()
    {
        QFETCH(bool, startNormalQuit);
        // Only click in a child process. The parent must observe actual process exit,
        // even if the button hides all windows while a worker is still blocked.
        const auto path = qEnvironmentVariable("VIOLA_FORCE_QUIT_TEST_DIR");
        if (path.isEmpty()) {
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            QProcess child;
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("VIOLA_FORCE_QUIT_TEST_DIR"), directory.path());
            child.setProcessEnvironment(env);
            const auto test = QString::fromLatin1(QTest::currentTestFunction()) + QLatin1Char(':')
                + QString::fromLatin1(QTest::currentDataTag());
            child.start(QCoreApplication::applicationFilePath(), {test, "-o", "-,txt"});
            QVERIFY2(child.waitForFinished(10000), qPrintable(child.errorString()));
            QElapsedTimer exited;
            exited.start();
            QCOMPARE(child.exitStatus(), QProcess::NormalExit);
            QVERIFY2(child.exitCode() == 0, child.readAllStandardOutput().constData());
            QFile click(directory.filePath(QStringLiteral("click-ms")));
            QVERIFY(click.open(QIODevice::ReadOnly));
            const auto elapsed = exited.msecsSinceReference() - click.readAll().toLongLong();
            qInfo() << "Force quit to process exit (ms):" << elapsed;
            QVERIFY(elapsed >= 0 && elapsed < 1000);
            AppConfig saved;
            QVERIFY(JsonConfigStore(directory.path()).load(saved));
            // Only a preceding normal quit should have flushed the pending changes.
            QCOMPARE(saved.replicas.size(), startNormalQuit ? 2 : 0);
            return;
        }

        JsonConfigStore store(path);
        AppConfig config;
        config.keepInTray = true;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        static QSemaphore capturing;
        auto api = functions();
        api.captureWindow = [](std::uintptr_t, std::int32_t*, std::int32_t*, std::uint8_t**) -> std::int32_t {
            capturing.release();
            QThread::sleep(15);
            return -2;
        };
        NativeGateway gateway(api);
        MainWindow manager(gateway, path);
        manager.show();
        auto* forceQuit = manager.findChild<QPushButton*>(QStringLiteral("forceQuitButton"));
        QVERIFY(forceQuit != nullptr);
        QVERIFY(forceQuit->isVisible());
        auto* tabs = manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"));
        QVERIFY(tabs != nullptr);
        QVERIFY(!tabs->isAncestorOf(forceQuit));

        manager.resize(manager.minimumSize());
        QCoreApplication::processEvents();
        QVERIFY(forceQuit->isVisible());
        QVERIFY(forceQuit->height() > 0);

        auto* persistTimer = manager.services_.persistence.findChild<QTimer*>();
        QVERIFY(persistTimer);
        persistTimer->setInterval(60000);
        static_cast<void>(manager.createReplica());
        static_cast<void>(manager.createReplica());
        QCOMPARE(manager.activeReplicaCount(), std::size_t{2});
        QVERIFY(persistTimer->isActive());
        QVERIFY(manager.services_.statistics.requestFrame(1, 123) != 0);
        QVERIFY(capturing.tryAcquire(1, 3000));
        if (startNormalQuit) {
            manager.requestQuit();
            QVERIFY(manager.isVisible());
            QVERIFY(!tabs->isEnabled());
        }
        QVERIFY(forceQuit->isEnabled());
        QFile click(path + QStringLiteral("/click-ms"));
        QVERIFY(click.open(QIODevice::WriteOnly));
        QElapsedTimer clicked;
        clicked.start();
        click.write(QByteArray::number(clicked.msecsSinceReference()));
        click.close();
        QTest::mousePress(forceQuit, Qt::LeftButton);
        QFAIL("Force quit must terminate the process on press");
    }

    void presetSaveAndLoadRestoresReplicas()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        auto* window = manager.createReplica();
        auto* row = manager.replicaRows().first();
        auto* interval = row->findChild<QComboBox*>(QStringLiteral("statisticsInterval"));
        QVERIFY(interval != nullptr);
        interval->setCurrentIndex(interval->findData(1500));

        auto* saveButton = manager.findChild<QPushButton*>(QStringLiteral("savePreset1"));
        QVERIFY(saveButton != nullptr);
        QTest::mouseClick(saveButton, Qt::LeftButton);
        QCoreApplication::processEvents();

        window->close();
        QCoreApplication::processEvents();
        QCOMPARE(manager.activeReplicaCount(), std::size_t{0});

        auto* loadButton = manager.findChild<QPushButton*>(QStringLiteral("loadPreset1"));
        QVERIFY(loadButton != nullptr);
        QTest::mouseClick(loadButton, Qt::LeftButton);
        QCoreApplication::processEvents();

        QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
        QCOMPARE(manager.replicaWindows().first()->statisticsIntervalMs(), 1500);
    }

    void startupPresetOverridesCachedGeometry_data()
    {
        QTest::addColumn<int>("defaultSlot");
        QTest::addColumn<bool>("hasFirstPreset");
        QTest::addColumn<int>("expectedSlot");
        QTest::newRow("unset-uses-preset-1") << 0 << true << 1;
        QTest::newRow("explicit-preset-1") << 1 << true << 1;
        QTest::newRow("explicit-preset-2") << 2 << true << 2;
        QTest::newRow("no-preset-1-keeps-cache") << 0 << false << 0;
        QTest::newRow("empty-default-keeps-cache") << 3 << true << 0;
    }

    void startupPresetOverridesCachedGeometry()
    {
        QFETCH(int, defaultSlot);
        QFETCH(bool, hasFirstPreset);
        QFETCH(int, expectedSlot);
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path());
        AppConfig config;
        ReplicaConfig cached;
        cached.position = QPoint(30, 40);
        cached.size = QSize(410, 270);
        cached.statisticsIntervalMs = 3000;
        config.replicas = {cached};
        auto first = cached;
        first.position = QPoint(120, 140);
        first.size = QSize(520, 340);
        first.statisticsIntervalMs = 1500;
        config.presets[0].hasConfig = hasFirstPreset;
        config.presets[0].replicas = {first};
        auto second = cached;
        second.position = QPoint(240, 260);
        second.size = QSize(630, 410);
        second.statisticsIntervalMs = 2500;
        config.presets[1].hasConfig = true;
        config.presets[1].replicas = {second};
        config.defaultPresetSlot = defaultSlot;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        manager.show();
        QCoreApplication::processEvents();
        QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
        const auto expected = expectedSlot == 1 ? first : expectedSlot == 2 ? second : cached;
        const auto verify = [&] {
            auto* window = manager.replicaWindows().first();
            QCOMPARE(window->pos(), expected.position);
            QCOMPARE(window->size(), expected.size);
            QCOMPARE(window->statisticsIntervalMs(), expected.statisticsIntervalMs);
        };
        verify();
        if (expectedSlot > 0) {
            auto* load = manager.findChild<QPushButton*>(QStringLiteral("loadPreset%1").arg(expectedSlot));
            QVERIFY(load);
            QTest::mouseClick(load, Qt::LeftButton);
            QCoreApplication::processEvents();
            QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
            verify();
        }
    }

    void defaultPresetLoadsOnStartup()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.presets[1].name = QStringLiteral("默认预设");
        config.presets[1].hasConfig = true;
        config.regionPresets.append({QStringLiteral("全局区域"), QRect(5, 6, 70, 80), 2500});
        config.colorRules.append({
            7, QStringLiteral("全局规则"), QStringLiteral("红色"), QStringLiteral(">=20"),
            TriggerFeedback::None, QString{}, PostTriggerAction::Loop});
        config.presets[1].replicas.append({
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
        config.defaultPresetSlot = 2;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        QCoreApplication::processEvents();

        QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
        QCOMPARE(manager.replicaWindows().first()->statisticsIntervalMs(), 1500);
        auto* regionTable = manager.findChild<QTableWidget*>(QStringLiteral("regionPresetTable"));
        auto* ruleTable = manager.findChild<QTableWidget*>(QStringLiteral("colorRuleTable"));
        QVERIFY(regionTable != nullptr);
        QVERIFY(ruleTable != nullptr);
        QCOMPARE(regionTable->rowCount(), 1);
        QCOMPARE(regionTable->item(0, 0)->text(), QStringLiteral("全局区域"));
        QCOMPARE(ruleTable->rowCount(), 1);
        QCOMPARE(ruleTable->item(0, 1)->text(), QStringLiteral("全局规则"));
        auto* radio = manager.findChild<QRadioButton*>(QStringLiteral("presetDefault2"));
        QVERIFY(radio != nullptr);
        QVERIFY(radio->isChecked());
    }

    void copyingReplicaScrollsToNewRow()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        manager.findChild<QTabWidget*>(QStringLiteral("mainTabs"))->setCurrentIndex(1);
        for (int index = 0; index < 10; ++index) {
            static_cast<void>(manager.createReplica());
        }
        QCoreApplication::processEvents();
        auto* scroll = manager.findChild<QScrollArea*>(QStringLiteral("replicaListScroll"));
        QVERIFY(scroll != nullptr);
        scroll->setFixedHeight(270);
        QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);

        auto* firstRow = manager.replicaRows().first();
        firstRow->findChild<QPushButton*>(QStringLiteral("replicaDetailsToggle"))->click();
        auto* copyButton = firstRow->findChild<QPushButton*>(QStringLiteral("copyReplica"));
        QVERIFY(copyButton != nullptr);
        QTest::mouseClick(copyButton, Qt::LeftButton);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();

        ReplicaRow* newRow = nullptr;
        for (auto* row : manager.replicaRows()) {
            if (row->replicaId() == static_cast<ReplicaId>(manager.activeReplicaCount())) {
                newRow = row;
            }
        }
        QVERIFY(newRow != nullptr);
        QVERIFY(scroll->verticalScrollBar()->value() > 0);
        QVERIFY(newRow->geometry().bottom()
            <= scroll->verticalScrollBar()->value() + scroll->viewport()->height() + 1);
    }

    void replicaRowCollapseTogglesContent()
    {
        ReplicaRow row(1);
        auto* collapseButton = row.findChild<QPushButton*>(QStringLiteral("collapseReplica"));
        QVERIFY(collapseButton != nullptr);
        auto* sourceCombo = row.findChild<QComboBox*>(QStringLiteral("sourceCombo"));
        auto* closeButton = row.findChild<QPushButton*>(QStringLiteral("closeButton"));
        QVERIFY(sourceCombo != nullptr && closeButton != nullptr);
        QVERIFY(!row.collapsed());
        auto* details = row.findChild<QPushButton*>(QStringLiteral("replicaDetailsToggle"));
        QVERIFY(details);
        QVERIFY(!sourceCombo->isVisibleTo(&row));
        const int compactHeight = row.sizeHint().height();
        details->click();
        QVERIFY(row.sizeHint().height() > compactHeight);
        QVERIFY(sourceCombo->isVisibleTo(&row));
        QVERIFY(closeButton->isVisibleTo(&row));

        QTest::mouseClick(collapseButton, Qt::LeftButton);
        QVERIFY(row.collapsed());
        QVERIFY(!sourceCombo->isVisibleTo(&row));
        QVERIFY(!closeButton->isVisibleTo(&row));

        QTest::mouseClick(collapseButton, Qt::LeftButton);
        QVERIFY(!row.collapsed());
        QVERIFY(sourceCombo->isVisibleTo(&row));
    }

    void collapsedReplicaRestoresCollapsed()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.replicas.append({
            QStringLiteral("EVE - Offline Pilot"),
            QRect{},
            1000,
            {0, 0},
            false,
            1,
            true,
            true,
            QPoint(10, 10),
            QSize(360, 240),
            QColor(46, 204, 64),
            QColor(41, 121, 255),
        });
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        QCoreApplication::processEvents();

        QCOMPARE(manager.activeReplicaCount(), std::size_t{1});
        QVERIFY(manager.replicaRows().first()->collapsed());
        QVERIFY(manager.replicaRows().first()->groupHeader()->text().contains(QStringLiteral("Offline Pilot")));
    }

    void keepInTrayOptionPersistsAndRestores()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.keepInTray = true;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        auto* checkBox = manager.findChild<QCheckBox*>(QStringLiteral("keepInTray"));
        QVERIFY(checkBox != nullptr);
        QVERIFY(checkBox->isChecked());
        QVERIFY(manager.isVisible());

        checkBox->setChecked(false);
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QVERIFY(!config.keepInTray);
    }

    void homeCaptureStatusTracksSamplingAndBackendChanges()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        auto* status = manager.findChild<QLabel*>(QStringLiteral("statisticsCaptureStatus"));
        auto* backend = manager.findChild<QComboBox*>(QStringLiteral("statisticsCaptureBackend"));
        QVERIFY(status && backend);
        const auto inactive = status->text();
        QVERIFY(inactive.contains(QStringLiteral("没有采样任务")));
        QVERIFY(inactive.contains(QStringLiteral("统计间隔")));
        auto& scheduler = manager.services_.statistics;
        auto& readback = gateway.regionReadback();
        scheduler.upsert(1, 123, std::nullopt, 3000);
        QCOMPARE(status->text(), QStringLiteral("等待下一次采样"));
        scheduler.upsert(2, 123, std::nullopt, 3000);
        scheduler.remove(1);
        QCOMPARE(status->text(), QStringLiteral("等待下一次采样"));

        // A queued message can arrive after the last registration disappears.
        // An identical result after resuming will not emit another message.
        const auto recent = QStringLiteral("最近采样使用 WGC");
        emit readback.statusChanged(readback.generation(), recent);
        scheduler.remove(2);
        QCoreApplication::sendPostedEvents(&manager, QEvent::MetaCall);
        QCOMPARE(status->text(), inactive);
        scheduler.upsert(1, 123, std::nullopt, 3000);
        QCOMPARE(status->text(), recent);
        manager.refreshHomePage();
        QCOMPARE(status->text(), recent);

        emit readback.statusChanged(readback.generation(), recent);
        backend->setCurrentIndex(1);
        QCOMPARE(status->text(), QStringLiteral("已选择原方式"));
        scheduler.remove(1);
        QCOMPARE(status->text(), inactive);
        backend->setCurrentIndex(0);
        QCOMPARE(status->text(), inactive);
        scheduler.upsert(1, 123, std::nullopt, 3000);
        QCoreApplication::sendPostedEvents(&manager, QEvent::MetaCall);
        QCOMPARE(status->text(), QStringLiteral("等待下一次采样"));
        scheduler.remove(1);
    }

    void homeThemeUpdatesOpenWindowsAndPersists()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NativeGateway gateway(functions());
        const auto checkTheme = [](QWidget& window, AppTheme expected) {
            auto* box = window.findChild<QComboBox*>(QStringLiteral("themeChoice"));
            QVERIFY(box);
            QCOMPARE(box->currentData().value<AppTheme>(), expected);
            QCOMPARE(qApp->styleSheet(), appStyleSheet(expected));
        };
        {
            MainWindow window(gateway, directory.path());
            checkTheme(window, AppTheme::Black);
            QDialog dialog(&window);
            dialog.show();
            auto* box = window.findChild<QComboBox*>(QStringLiteral("themeChoice"));
            QVERIFY(box);
            box->setCurrentText(QStringLiteral("白色"));
            checkTheme(window, AppTheme::White);
            QCOMPARE(dialog.grab().toImage().pixelColor(1, 1), QColor("#F3F6FA"));
        }
        {
            MainWindow window(gateway, directory.path());
            checkTheme(window, AppTheme::White);
            auto* box = window.findChild<QComboBox*>(QStringLiteral("themeChoice"));
            QVERIFY(box);
            box->setCurrentText(QStringLiteral("黑色"));
            checkTheme(window, AppTheme::Black);
        }
        MainWindow reopened(gateway, directory.path());
        checkTheme(reopened, AppTheme::Black);
    }

    void captureBackendSwitchPersistsWithoutRecreatingReplicas()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        NativeGateway gateway(functions());
        {
            MainWindow manager(gateway, directory.path());
            auto* box = manager.findChild<QComboBox*>(QStringLiteral("statisticsCaptureBackend"));
            QVERIFY(box);
            QCOMPARE(box->currentIndex(), 0);
            QVERIFY(box->currentText().contains(QStringLiteral("WGC")));
            QVERIFY(gateway.regionReadback().enabled());
            QPointer<ReplicaWindow> replica = manager.createReplica();
            box->setCurrentIndex(1);
            QVERIFY(!gateway.regionReadback().enabled());
            QVERIFY(replica);
        }
        NativeGateway restored(functions());
        MainWindow manager(restored, directory.path());
        auto* box = manager.findChild<QComboBox*>(QStringLiteral("statisticsCaptureBackend"));
        QVERIFY(box);
        QCOMPARE(box->currentIndex(), 1);
        QVERIFY(!restored.regionReadback().enabled());
        box->setCurrentIndex(0);
        QVERIFY(restored.regionReadback().enabled());
        AppConfig persisted;
        QString error;
        QVERIFY2(JsonConfigStore(directory.path()).load(persisted, &error), qPrintable(error));
        QVERIFY(persisted.useGraphicsCapture);
    }

    void clickRaiseOptionIsGlobalAndPersists()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.raiseReplicaOnClick = false;
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        auto* checkBox = manager.findChild<QCheckBox*>(
            QStringLiteral("raiseReplicaOnClick"));
        QVERIFY(checkBox != nullptr);
        QVERIFY(!checkBox->isChecked());

        auto* first = manager.createReplica();
        auto* second = manager.createReplica();
        QVERIFY(!first->raiseOnClickEnabled());
        QVERIFY(!second->raiseOnClickEnabled());

        checkBox->setChecked(true);
        QVERIFY(first->raiseOnClickEnabled());
        QVERIFY(second->raiseOnClickEnabled());

        AppConfig persisted;
        QVERIFY2(store.load(persisted, &error), qPrintable(error));
        QVERIFY(persisted.raiseReplicaOnClick);
    }

    void hiddenManagerCanBeRestoredAndActivated()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        QCoreApplication::processEvents();
        manager.hide();
        QVERIFY(manager.isHidden());

        manager.showAndActivate();
        QCoreApplication::processEvents();
        QVERIFY(manager.isVisible());
        QVERIFY(!manager.isMinimized());
    }

    void startupPresetRecoversPartialPreviewFailureWithoutLoading()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        AppConfig config;
        config.restoreWindowsWithGame = true;
        config.defaultPresetSlot = 1;
        config.presets[0].hasConfig = true;
        for (int index = 0; index < 4; ++index) {
            ReplicaConfig replica;
            replica.id = QStringLiteral("saved-%1").arg(index);
            replica.sourceTitle = index < 2 ? QStringLiteral("EVE - A") : QStringLiteral("EVE - B");
            replica.position = QPoint(100 + index * 40, 120 + index * 40);
            replica.size = QSize(360, 240);
            config.presets[0].replicas.append(replica);
        }
        JsonConfigStore store(directory.path());
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        setMockWindow(0, 777, L"EVE - A");
        setMockWindow(1, 888, L"EVE - B");
        mockWindowCount = 2;
        mockRejectedSource = 888;
        mockRecoveredSourceUpdates = 0;
        // Restore globals even if a verification returns early.
        const auto reset = qScopeGuard([] {
            mockRejectedSource = 0;
            mockWindowCount = 0;
        });
        NativeGateway gateway(functions());
        MainWindow manager(gateway, directory.path());
        manager.show();
        QCoreApplication::processEvents();
        QCOMPARE(manager.activeReplicaCount(), std::size_t{4});
        QCOMPARE(manager.replicaRows().size(), 4);
        QCOMPARE(mockRecoveredSourceUpdates, 0);

        mockRejectedSource = 0;
        QTRY_VERIFY_WITH_TIMEOUT(mockRecoveredSourceUpdates > 0, 3500);
        QCOMPARE(manager.activeReplicaCount(), std::size_t{4});
        for (int index = 0; index < 4; ++index) {
            auto* window = manager.replicaWindows().at(index);
            QVERIFY(window->source().has_value());
            QCOMPARE(window->source()->title, config.presets[0].replicas.at(index).sourceTitle);
            QCOMPARE(window->pos(), config.presets[0].replicas.at(index).position);
            QVERIFY(window->isVisible());
        }

        // A real account disappearance still closes its windows, then the
        // catalog timer must restore both saved instances after it returns.
        mockWindowCount = 1;
        mockRejectedSource = 888;
        QTRY_COMPARE_WITH_TIMEOUT(manager.activeReplicaCount(), std::size_t{2}, 3500);
        mockWindowCount = 2;
        mockRejectedSource = 0;
        QTRY_COMPARE_WITH_TIMEOUT(manager.activeReplicaCount(), std::size_t{4}, 6500);
        QTest::qWait(550);
        AppConfig saved;
        QVERIFY2(store.load(saved, &error), qPrintable(error));
        QCOMPARE(saved.replicas.size(), 4);
        QSet<QString> ids;
        for (const auto& replica : saved.replicas) { ids.insert(replica.id); }
        QCOMPARE(ids.size(), 4);
        QCOMPARE(saved.presets[0].replicas, config.presets[0].replicas);
    }

    void gameRestoreOptionRebindsMissingPresetWindowAtSavedGeometry()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.path();
        JsonConfigStore store(path);
        AppConfig config;
        config.restoreWindowsWithGame = true;
        config.defaultPresetSlot = 1;
        config.presets[0].hasConfig = true;
        config.presets[0].replicas.append({
            QStringLiteral("EVE Online - Alpha"),
            QRect(1200, 80, 640, 480),
            1500,
            {0, 0},
            false,
            1,
            true,
            false,
            QPoint(321, 234),
            QSize(700, 460),
            QColor(46, 204, 64),
            QColor(41, 121, 255),
        });
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));

        mockWindowCount = 0;
        NativeGateway gateway(functions());
        MainWindow manager(gateway, path);
        manager.show();
        QCoreApplication::processEvents();
        QCOMPARE(manager.activeReplicaCount(), std::size_t{0});

        QTest::qWait(650);
        AppConfig persisted;
        QVERIFY2(store.load(persisted, &error), qPrintable(error));
        QCOMPARE(
            persisted.presets[0].replicas.first().sourceTitle,
            QStringLiteral("EVE Online - Alpha"));

        setMockWindow(0, 777, L"EVE Online - Alpha");
        mockSourceWidth = 800;
        mockSourceHeight = 600;
        mockWindowCount = 1;
        QTRY_COMPARE_WITH_TIMEOUT(manager.activeReplicaCount(), std::size_t{1}, 6500);
        auto* replica = manager.replicaWindows().first();
        QVERIFY(replica->source().has_value());
        QCOMPARE(replica->source()->hwnd, std::uintptr_t{777});
        QCOMPARE(replica->capturedRegion(), std::optional<QRect>(QRect(1200, 80, 640, 480)));
        QVERIFY(replica->displaySourceRegion().isEmpty());
        mockSourceWidth = 1920;
        mockSourceHeight = 1080;
        QTRY_COMPARE_WITH_TIMEOUT(replica->displaySourceRegion(), QRect(1200, 80, 640, 480), 5000);
        QCOMPARE(replica->pos(), QPoint(321, 234));
        QCOMPARE(replica->width(), 700);

        auto* restoreCheck = manager.findChild<QCheckBox*>(
            QStringLiteral("restoreWindowsWithGame"));
        auto* trayCheck = manager.findChild<QCheckBox*>(QStringLiteral("keepInTray"));
        QVERIFY(restoreCheck != nullptr && trayCheck != nullptr);
        QVERIFY(restoreCheck->isChecked());
        QVERIFY(trayCheck->geometry().bottom() < restoreCheck->geometry().top());

        mockWindowCount = 0;
        mockUpdateStatus = -9;
        QTRY_COMPARE_WITH_TIMEOUT(manager.activeReplicaCount(), std::size_t{0}, 3000);

        mockUpdateStatus = 0;
        setMockWindow(0, 888, L"EVE Online - Alpha");
        mockWindowCount = 1;
        QTRY_COMPARE_WITH_TIMEOUT(manager.activeReplicaCount(), std::size_t{1}, 6500);
        auto* restored = manager.replicaWindows().first();
        QVERIFY(restored->source().has_value());
        QCOMPARE(restored->source()->hwnd, std::uintptr_t{888});
        QCOMPARE(
            restored->capturedRegion(),
            std::optional<QRect>(QRect(1200, 80, 640, 480)));
        QCOMPARE(restored->pos(), QPoint(321, 234));

        mockWindowCount = 0;
        mockUpdateStatus = 0;
        mockSourceWidth = 1920;
        mockSourceHeight = 1080;
    }

    void closingHiddenManagerStillRunsCloseLogic()
    {
        NativeGateway gateway(functions());
        MainWindow manager(gateway, freshConfigPath());
        manager.show();
        static_cast<void>(manager.createReplica());
        QCoreApplication::processEvents();

        manager.hide();
        QCoreApplication::processEvents();
        QVERIFY(!manager.isVisible());

        manager.close();
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();

        QCOMPARE(manager.activeReplicaCount(), std::size_t{0});
    }
};

QTEST_MAIN(MainWindowTest)

#include "main_window_test.moc"
