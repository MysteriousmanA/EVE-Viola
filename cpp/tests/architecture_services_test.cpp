#include <stdexcept>
#include <utility>
#include <QtTest>
#include <QTemporaryDir>
#include <QTimer>
#include "config/json_config_store.h"
#include "features/color_rule/logic_binding_plan.h"
#include "config/logic_migration.h"
#include <QSemaphore>
#include <QScopeGuard>
#include <atomic>
#include "app/activation_coordinator.h"
#include "features/region_preset/preset_service.h"
#include "features/replica/replica_controller.h"
#include "features/replica/replica_restore_plan.h"
#include "runtime/runtime_policy.h"
#include "runtime/audio_feedback_manager.h"
#include "runtime/window_color_logic_runtime.h"
#include "platform/window_catalog.h"
#include "platform/native_gateway.h"

namespace {
class SilentAudioChannel final : public AudioChannelBackend {
public:
    using AudioChannelBackend::AudioChannelBackend;
    bool playFile(quint64, const QString&) override { return false; }
    void stopPlayback() override {}
};

class LogicTarget final : public ReplicaColorLogicTarget {
public:
    bool isClosing() const override { return false; }
    std::optional<quintptr> sourceHandle() const override { return 123; }
    int statisticsIntervalMs() const override { return 1500; }
    void enableSharedLogic() override { shared = true; }
    void setRequiredColors(const QList<PixelColorTarget>& targets) override { colors = targets; }
    void applyVisualState(const WindowColorLogicVisualState& state) override { flash = state.flashing; }
    void announceTrigger(int ruleNumber) override { triggers.append(ruleNumber); }
    void notifyTrigger(int ruleNumber) override { notifications.append(ruleNumber); }
    bool showPopup(quint64 token, std::function<void()> completed) override
    {
        popups.insert(token, std::move(completed));
        return true;
    }
    void cancelPopup(quint64 token) override { popups.remove(token); }
    void clearPopups() override { popups.clear(); }

    bool shared{};
    bool flash{};
    QList<PixelColorTarget> colors;
    QList<int> triggers;
    QList<int> notifications;
    QHash<quint64, std::function<void()>> popups;
};

class Replica final : public CloseableReplica {
public:
    explicit Replica(int& closed) : closed_(closed) {}
    void closeReplica() noexcept override { ++closed_; }
private:
    int& closed_;
};
ReplicaId create(ReplicaController& controller, int& closed)
{
    return controller.create([&closed](ReplicaId, ReplicaManager::CloseCallback) {
        return std::make_unique<Replica>(closed);
    });
}
}

class ArchitectureServicesTest final : public QObject {
    Q_OBJECT
private slots:
    void sharedColorLogicAcceptsAReplacementTargetWithoutWidgets()
    {
        AudioFeedbackManager audio([](QObject* parent) { return new SilentAudioChannel(parent); });
        WindowColorLogicRuntime runtime(audio);
        LogicTarget original;
        LogicTarget replacement;
        ColorRule rule;
        rule.number = 7;
        rule.targetReplicaId = QStringLiteral("sample");
        rule.triggerFeedback = TriggerFeedback::Popup;
        rule.postTriggerAction = PostTriggerAction::ReverseWait;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, rule.targetReplicaId}};
        runtime.configure({rule});
        runtime.attach(rule.targetReplicaId, &original);

        QVERIFY(original.shared);
        QCOMPARE(original.colors, (QList<PixelColorTarget>{{QStringLiteral("红色"), -1}}));
        const PixelStatistics sample{2, 2, 0};
        emit original.statisticsAvailable(sample);
        QCOMPARE(original.triggers, QList<int>{rule.number});
        QCOMPARE(original.popups.size(), 1);
        QVERIFY(original.flash);

        runtime.attach(rule.targetReplicaId, &replacement);
        QVERIFY(original.colors.isEmpty());
        QVERIFY(original.popups.isEmpty());
        QVERIFY(!original.flash);
        QVERIFY(replacement.shared);
        emit replacement.statisticsAvailable(sample);
        QCOMPARE(replacement.popups.size(), 1);
        const auto complete = replacement.popups.take(replacement.popups.constBegin().key());
        complete();
        QVERIFY(!replacement.flash);
        runtime.stop();
    }

    void customModesPreservePendingFeedbackAndSeparateMonitoringFromActions()
    {
        AudioFeedbackManager audio([](QObject* parent) { return new SilentAudioChannel(parent); });
        WindowColorLogicRuntime runtime(audio);
        LogicTarget target;
        ColorRule rule;
        rule.number = 7;
        rule.targetReplicaId = QStringLiteral("sample");
        rule.triggerFeedback = TriggerFeedback::Popup;
        rule.postTriggerAction = PostTriggerAction::ReverseWait;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=2"), -1, rule.targetReplicaId}};
        runtime.configure({rule});
        runtime.attach(rule.targetReplicaId, &target);
        const PixelStatistics match{2, 2, 0};
        emit target.statisticsAvailable(match);
        QCOMPARE(target.popups.size(), 1);
        auto mode = DesktopPetMode::Resident;
        mode.name = QStringLiteral("静默切窗");
        mode.allowJump = false;
        mode.notifyAstrBot = true;
        runtime.setMode(mode);
        QCOMPARE(target.popups.size(), 1);
        const auto complete = target.popups.take(target.popups.constBegin().key());
        complete();
        QVERIFY(!target.flash);
        emit target.statisticsAvailable(match);
        QCOMPARE(target.triggers.size(), 1);

        mode.triggerLogic = false;
        runtime.setMode(mode);
        QVERIFY(!target.colors.isEmpty());
        emit target.statisticsAvailable(match);
        mode.notifyAstrBot = false;
        runtime.setMode(mode);
        emit target.statisticsAvailable(match);
        QCOMPARE(target.notifications, QList<int>{rule.number});
        QCOMPARE(target.triggers.size(), 1);
        QVERIFY(target.popups.isEmpty());
        QVERIFY(!target.flash);

        mode.monitorLogic = false;
        runtime.setMode(mode);
        QVERIFY(target.colors.isEmpty());
        emit target.statisticsAvailable(match);
        QCOMPARE(target.notifications.size(), 1);
        runtime.setMode(DesktopPetMode::Resident);
        QVERIFY(!target.colors.isEmpty());
        emit target.statisticsAvailable(match);
        QCOMPARE(target.triggers.size(), 2);
        runtime.stop();
    }

    void failedBackgroundActivationCanRecover()
    {
        std::atomic<int> calls{};
        ActivationCoordinator coordinator([&](std::uintptr_t hwnd) {
            if (++calls == 1) { throw NativeException(QStringLiteral("test"), -1); }
            return hwnd;
        });
        coordinator.queueAutomaticActivation(1, 3, 10000);
        coordinator.flushAutomaticActivationsAsync();
        QTRY_VERIFY(coordinator.automaticActivation_.isFinished());
        // A failed attempt cannot start the successful-activation cooldown.
        coordinator.queueAutomaticActivation(1, 3, 10000);
        coordinator.flushAutomaticActivationsAsync();
        QTRY_VERIFY(coordinator.automaticActivation_.isFinished());
        QCOMPARE(calls.load(), 2);
    }
    void automaticActivationDoesNotBlockTheEventLoopOrOverlap()
    {
        QSemaphore release;
        std::atomic<int> calls{};
        std::atomic<std::int64_t> now{1000};
        ActivationCoordinator coordinator([&](std::uintptr_t hwnd) {
            ++calls;
            release.acquire();
            return hwnd;
        }, [&] { return now.load(); });
        // Release a blocked worker even if a test assertion returns early.
        const auto unblock = qScopeGuard([&] { release.release(2); });
        coordinator.queueAutomaticActivation(1, 3, 500);
        coordinator.flushAutomaticActivationsAsync();
        bool eventDelivered = false;
        QTimer::singleShot(0, [&] { eventDelivered = true; });
        QTRY_VERIFY(eventDelivered && calls.load() == 1);
        coordinator.queueAutomaticActivation(1, 3, 500);
        coordinator.flushAutomaticActivationsAsync();
        QCOMPARE(calls.load(), 1);
        release.release();
        // A synchronous request must also respect the background operation's cooldown.
        QTRY_VERIFY(coordinator.automaticActivation_.isFinished());
        coordinator.queueAutomaticActivation(1, 3, 500);
        coordinator.flushAutomaticActivations();
        QCOMPARE(calls.load(), 1);
        now = 1600;
        release.release();
        coordinator.queueAutomaticActivation(1, 3, 500);
        coordinator.flushAutomaticActivations();
        QCOMPARE(calls.load(), 2);
    }
    void snapshotsPreserveOrderAndDormantConfiguration()
    {
        int closed = 0;
        ReplicaController controller;
        const auto first = create(controller, closed);
        const auto second = create(controller, closed);
        controller.update(first, [](ReplicaConfig& state) { state.sourceTitle = QStringLiteral("Alpha"); });
        controller.update(second, [](ReplicaConfig& state) { state.sourceTitle = QStringLiteral("Beta"); });
        ReplicaConfig dormant;
        dormant.sourceTitle = QStringLiteral("Gamma");
        controller.appendDormant(dormant);
        QVERIFY(controller.reorder(second, first, false));
        const auto snapshot = controller.snapshot();
        QCOMPARE(snapshot.size(), 3);
        QCOMPARE(snapshot[0].sourceTitle, QStringLiteral("Beta"));
        QCOMPARE(snapshot[1].sourceTitle, QStringLiteral("Alpha"));
        QCOMPARE(snapshot[2], dormant);
        controller.closeAll();
        QCOMPARE(closed, 2);
        QCOMPARE(controller.count(), std::size_t{0});
    }
    void hiddenWindowInvariantsBelongToController()
    {
        int closed = 0;
        ReplicaController controller;
        const auto id = create(controller, closed);
        controller.update(id, [](ReplicaConfig& state) {
            state.colorLogicSlotRule[0] = 7;
            state.colorLogicSlotRule[1] = 9;
            state.activeColorLogicSlot = 2;
        });
        const auto hidden = controller.setUserVisible(id, false);
        QVERIFY(!hidden.visible);
        QVERIFY(hidden.colorLogicEnabled);
        QCOMPARE(hidden.colorLogicSlotRule[0], 7);
        QCOMPARE(hidden.colorLogicSlotRule[1], 0);
        QCOMPARE(hidden.activeColorLogicSlot, 1);
        QCOMPARE(controller.snapshot().first(), hidden);
        QVERIFY(controller.setUserVisible(id, true).visible);
    }
    void temporaryModesComposeWithoutChangingUserState()
    {
        RuntimePolicy policy;
        QVERIFY(policy.replicaVisible(true));
        policy.regionCapture = true;
        policy.desktopPetMode = DesktopPetMode::Fish;
        policy.regionCapture = false;
        QVERIFY(!policy.replicaVisible(true));
        QVERIFY(!policy.audioEnabled());
        QVERIFY(!policy.automaticActivation(true));
        policy.desktopPetMode = DesktopPetMode::Resident;
        policy.desktopPetMode.showReplicas = false;
        QVERIFY(!policy.replicaVisible(true));
        QVERIFY(policy.audioEnabled());
        QVERIFY(policy.automaticActivation(true));
        policy.desktopPetMode.allowJump = false;
        QVERIFY(!policy.automaticActivation(true));
        QVERIFY(policy.audioEnabled());
        policy.desktopPetMode.showReplicas = true;
        policy.desktopPetMode.monitorLogic = false;
        QVERIFY(policy.replicaVisible(true));
        QVERIFY(!policy.audioEnabled());
        QVERIFY(!policy.automaticActivation(true));
        policy.desktopPetMode = DesktopPetMode::Resident;
        QVERIFY(policy.replicaVisible(true));
        QVERIFY(!policy.replicaVisible(false));
        QVERIFY(!policy.automaticActivation(false));
        policy.regionCapture = true;
        QVERIFY(!policy.automaticActivation(true));
        QVERIFY(policy.audioEnabled());
        policy.desktopPetMode = DesktopPetMode::DoNotDisturb;
        policy.regionCapture = false;
        QVERIFY(!policy.replicaVisible(true));
        QVERIFY(!policy.audioEnabled());
        QVERIFY(!policy.automaticActivation(true));
    }
    void restoreDefersAmbiguousOrMissingSourcesWithoutLosingConfiguration()
    {
        ReplicaConfig known, missing;
        known.sourceTitle = QStringLiteral("Alpha");
        known.capturedRegion = QRect(1200, 20, 640, 480);
        missing.sourceTitle = QStringLiteral("Beta");
        const QList<WindowInfo> duplicate{{1, known.sourceTitle}, {2, known.sourceTitle}};
        const auto ambiguous = planReplicaRestore({known, missing}, duplicate, true);
        QVERIFY(ambiguous.active.isEmpty());
        QCOMPARE(ambiguous.dormant, QList<ReplicaConfig>({known, missing}));
        const QList<WindowInfo> unique{{3, known.sourceTitle}};
        const auto plan = planReplicaRestore({known, missing}, unique, true);
        QCOMPARE(plan.active, QList<ReplicaConfig>({known}));
        QCOMPARE(plan.dormant, QList<ReplicaConfig>({missing}));
        ReplicaController controller;
        auto later = known;
        later.capturedRegion = QRect(80, 20, 160, 120);
        controller.appendDormant(known);
        controller.appendDormant(missing);
        controller.appendDormant(later);
        const auto takeRestorable = [&controller](const QList<WindowInfo>& windows) {
            return controller.takeDormantMatching([&windows](const ReplicaConfig& config) {
                return findReplicaRestoreSource(windows, config.sourceTitle) != nullptr;
            });
        };
        QVERIFY(takeRestorable(duplicate).isEmpty());
        QCOMPARE(controller.dormantConfigs(), (QList<ReplicaConfig>{known, missing, later}));
        QCOMPARE(takeRestorable(unique), (QList<ReplicaConfig>{later, known}));
        QCOMPARE(controller.dormantConfigs(), plan.dormant);
        QVERIFY(takeRestorable(unique).isEmpty());
    }
    void presetCollisionKeepsBindingAvailableForOtherPresets()
    {
        AppConfig config;
        const auto workspace = presetWorkspace(config);
        LogicBindingConfig a; a.ruleNumber = 1; a.sourceTitle = "EVE - A";
        LogicBindingConfig b; b.ruleNumber = 1; b.sourceTitle = "EVE - B";
        config.logicBindings = {a, b};
        QVERIFY(PresetService::save(workspace, 0, {}));
        config.logicBindings[1].sourceTitle = a.sourceTitle;
        QVERIFY(PresetService::save(workspace, 1, {}));
        QTemporaryDir directory;
        JsonConfigStore store(directory.path());
        QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        QVERIFY2(store.load(config, &error), qPrintable(error));
        QCOMPARE(config.logicBindings.size(), 2);
        QVERIFY(config.logicBindings[1].sourceTitle.isEmpty());
        QVERIFY(PresetService::load(workspace, 1));
        QCOMPARE(config.logicBindings[0].sourceTitle, a.sourceTitle);
        QVERIFY(config.logicBindings[1].sourceTitle.isEmpty());
        QVERIFY(!config.logicBindings[1].enabled);
        QVERIFY(PresetService::load(workspace, 0));
        QCOMPARE(config.logicBindings[1].sourceTitle, b.sourceTitle);
    }
    void presetsRecordLogicWindowOwnership_data()
    {
        QTest::addColumn<int>("windowCount");
        QTest::addColumn<bool>("wrongOwner");
        QTest::addColumn<bool>("enabled");
        QTest::addColumn<bool>("expectedEnabled");
        QTest::newRow("complete") << 2 << false << true << true;
        QTest::newRow("missing-one") << 1 << false << true << false;
        QTest::newRow("no-windows") << 0 << false << true << false;
        QTest::newRow("wrong-account") << 2 << true << true << false;
        QTest::newRow("manually-disabled") << 2 << false << false << false;
    }
    void presetsRecordLogicWindowOwnership()
    {
        QFETCH(int, windowCount);
        QFETCH(bool, wrongOwner);
        QFETCH(bool, enabled);
        QFETCH(bool, expectedEnabled);
        AppConfig config;
        config.regionPresets = {{QStringLiteral("first"), QRect(0, 0, 2, 1)},
            {QStringLiteral("second"), QRect(2, 0, 2, 1)}};
        const auto firstId = logicRegionPresetId(config.regionPresets[0]);
        const auto secondId = logicRegionPresetId(config.regionPresets[1]);
        ColorRule rule; rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=1"), -1, firstId},
            {QStringLiteral("红色"), QStringLiteral(">=1"), -1, secondId}};
        config.colorRules = {rule};
        LogicBindingConfig binding; binding.sourceTitle = QStringLiteral("EVE - A");
        binding.ruleNumber = 1; binding.enabled = enabled;
        binding.windowIds.insert(firstId, QStringLiteral("one"));
        binding.windowIds.insert(secondId, QStringLiteral("two"));
        config.logicBindings = {binding};
        QList<ReplicaConfig> windows;
        for (int index = 0; index < windowCount; ++index) {
            ReplicaConfig window;
            window.id = index == 0 ? QStringLiteral("one") : QStringLiteral("two");
            window.sourceTitle = wrongOwner && index == 1 ? QStringLiteral("EVE - B") : binding.sourceTitle;
            window.capturedRegion = QRect(0, 0, 1, 1); // Fine tuning does not change ownership.
            windows.append(window);
        }
        QVERIFY(PresetService::save(presetWorkspace(config), 0, windows));
        QVERIFY(config.presets[0].logicBindings);
        QCOMPARE(config.presets[0].logicBindings->first().enabled, expectedEnabled);
        // Later rebinding must not change the saved association or enabled state.
        config.logicBindings.first().enabled = !enabled;
        config.logicBindings.first().sourceTitle = QStringLiteral("EVE - B");
        config.logicBindings.first().windowIds.clear();
        QTemporaryDir directory; QVERIFY(directory.isValid());
        JsonConfigStore store(directory.path()); QString error;
        QVERIFY2(store.save(config, &error), qPrintable(error));
        AppConfig restored; QVERIFY2(store.load(restored, &error), qPrintable(error));
        QCOMPARE(restored.presets[0], config.presets[0]);
        const auto workspace = presetWorkspace(restored);
        QVERIFY(PresetService::load(workspace, 0));
        QCOMPARE(restored.replicas, windows);
        QCOMPARE(restored.logicBindings.first().enabled, expectedEnabled);
        QCOMPARE(restored.logicBindings.first().windowIds, binding.windowIds);
        QCOMPARE(restored.logicBindings.first().sourceTitle, binding.sourceTitle);
        // An updated definition needing another window cannot grow the preset.
        restored.regionPresets.append({QStringLiteral("third"), QRect(4, 0, 2, 1)});
        restored.colorRules.first().windowConditions.append(
            {QStringLiteral("红色"), QStringLiteral(">=1"), -1, logicRegionPresetId(restored.regionPresets.last())});
        QVERIFY(PresetService::load(workspace, 0));
        QVERIFY(!restored.logicBindings.first().enabled);
        QCOMPARE(restored.replicas, windows);
    }
    void legacyPresetsInferLogicStateIndependently_data()
    {
        QTest::addColumn<bool>("staleMapping");
        QTest::newRow("existing-ownership") << false;
        QTest::newRow("ownership-from-another-preset") << true;
    }
    void legacyPresetsInferLogicStateIndependently()
    {
        QFETCH(bool, staleMapping);
        AppConfig config;
        config.regionPresets = {{QStringLiteral("legacy-region"), QRect(0, 0, 2, 1)}};
        const auto regionId = logicRegionPresetId(config.regionPresets.first());
        ColorRule rule; rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=1"), -1, regionId}};
        config.colorRules = {rule};
        ReplicaConfig window; window.id = QStringLiteral("complete-window");
        window.sourceTitle = QStringLiteral("EVE - A");
        window.capturedRegion = config.regionPresets.first().region;
        LogicBindingConfig binding; binding.ruleNumber = 1; binding.sourceTitle = window.sourceTitle;
        binding.windowIds.insert(regionId, staleMapping ? QStringLiteral("other-preset-window") : window.id);
        config.logicBindings = {binding};
        config.presets[0].hasConfig = true;
        config.presets[1].hasConfig = true;
        config.presets[1].replicas = {window};
        const auto workspace = presetWorkspace(config);
        for (int cycle = 0; cycle < 3; ++cycle) {
            QVERIFY(PresetService::load(workspace, 0));
            QVERIFY(!config.logicBindings.first().enabled);
            QVERIFY(PresetService::load(workspace, 1));
            QVERIFY(config.logicBindings.first().enabled);
            QCOMPARE(config.logicBindings.first().windowIds.value(regionId), window.id);
            QCOMPARE(config.replicas.size(), 1);
        }
        // A same-sized window on another account does not keep this logic alive.
        config.presets[1].replicas.first().sourceTitle = QStringLiteral("EVE - B");
        QVERIFY(PresetService::load(workspace, 1));
        QVERIFY(!config.logicBindings.first().enabled);
        // Multiple possible owners are ambiguous and must not enable logic.
        config.presets[1].replicas = {window, window};
        config.presets[1].replicas.last().id = QStringLiteral("duplicate-region");
        config.logicBindings.first().windowIds[regionId] = QStringLiteral("stale-again");
        QVERIFY(PresetService::load(workspace, 1));
        QVERIFY(!config.logicBindings.first().enabled);
    }
    void legacySlotRestoresItsFineTunedGeneratedWindowAfterRename()
    {
        AppConfig config;
        const QRect region(0, 0, 20, 10);
        config.regionPresets = {{QStringLiteral("first"), region}, {QStringLiteral("second"), region}};
        const auto id = logicRegionPresetId(config.regionPresets.first());
        ColorRule rule;
        rule.number = 1;
        rule.windowConditions = {{QStringLiteral("红色"), QStringLiteral(">=1"), -1,
            QStringLiteral("region-preset:first")}};
        config.colorRules = {rule};
        LogicBindingConfig binding;
        binding.id = QStringLiteral("owner");
        binding.ruleNumber = rule.number;
        binding.sourceTitle = QStringLiteral("EVE - A");
        config.logicBindings = {binding};
        ReplicaConfig other;
        other.sourceTitle = binding.sourceTitle;
        other.capturedRegion = region;
        other.regionPresetName = config.regionPresets.last().name;
        ReplicaConfig saved;
        saved.sourceTitle = binding.sourceTitle;
        saved.id = QStringLiteral("logic:owner:copy:region-preset:first");
        saved.capturedRegion = QRect(2, 3, 4, 5);
        config.presets[0].hasConfig = true;
        config.presets[0].replicas = {other, saved};
        config.presets[1].hasConfig = true;
        config.presets[1].replicas = {other};

        migrateNamedRegionReferences(config);
        config.regionPresets.first().name = QStringLiteral("renamed");
        migrateNamedRegionReferences(config);
        QVERIFY(!config.presets[0].logicBindings);
        QCOMPARE(config.presets[0].replicas.last().regionPresetName, QStringLiteral("renamed"));
        const auto workspace = presetWorkspace(config);
        QVERIFY(PresetService::load(workspace, 0));
        QVERIFY(config.logicBindings.first().enabled);
        QCOMPARE(config.logicBindings.first().windowIds.value(id), saved.id);
        QCOMPARE(config.replicas.last().capturedRegion, saved.capturedRegion);
        QVERIFY(PresetService::load(workspace, 1));
        QVERIFY(!config.logicBindings.first().enabled);
    }
    void presetsKeepSnapshotsIndependentOfLaterEdits()
    {
        AppConfig config;
        const auto workspace = presetWorkspace(config);
        ReplicaConfig replica;
        replica.position = QPoint(42, -100);
        QVERIFY(PresetService::save(workspace, 0, {replica}));
        config.replicas = {ReplicaConfig{}};
        QVERIFY(PresetService::load(workspace, 0));
        QCOMPARE(config.replicas.first(), replica);
        config.defaultPresetSlot = 1;
        QVERIFY(PresetService::remove(workspace, 0));
        QCOMPARE(config.defaultPresetSlot, 0);
        QVERIFY(!PresetService::load(workspace, 0));
        QVERIFY(!PresetService::save(workspace, 3, {}));
    }
    void activationPolicyUsesInjectedClockAndInputQuietPeriod()
    {
        qint64 now = 1000;
        QList<std::uintptr_t> activated;
        ActivationCoordinator coordinator([&activated](std::uintptr_t hwnd) {
            activated.append(hwnd); return hwnd;
        }, [&now] { return now; });
        QVERIFY(coordinator.activateWindowWithCooldown(1, 1000));
        QVERIFY(!coordinator.activateWindowWithCooldown(2, 1000));
        now = 2000;
        QVERIFY(coordinator.activateWindowWithCooldown(2, 1000));
        coordinator.setAutomaticActivationMouseQuietPeriodMs(500);
        coordinator.noteInputPressed();
        now += 1000;
        coordinator.queueAutomaticActivation(1, 3, 0);
        coordinator.flushAutomaticActivations();
        QCOMPARE(activated.size(), 2);
        coordinator.noteInputReleased();
        now += 499;
        coordinator.queueAutomaticActivation(1, 3, 0);
        coordinator.flushAutomaticActivations();
        QCOMPARE(activated.size(), 2);
        ++now;
        coordinator.queueAutomaticActivation(1, 3, 0);
        coordinator.flushAutomaticActivations();
        QCOMPARE(activated.last(), std::uintptr_t{3});
    }
    void inputQuietPeriodRestartsAfterEachPressAndWaitsForAllInputs()
    {
        qint64 now = 1000;
        int activations = 0;
        ActivationCoordinator coordinator([&activations](std::uintptr_t hwnd) {
            ++activations;
            return hwnd;
        }, [&now] { return now; });
        coordinator.setAutomaticActivationMouseQuietPeriodMs(500);
        const auto flushActivation = [&coordinator] {
            coordinator.queueAutomaticActivation(1, 3, 0);
            coordinator.flushAutomaticActivations();
        };

        coordinator.noteInputPressed();
        coordinator.noteInputPressed();
        coordinator.noteInputReleased();
        now += 1000;
        flushActivation();
        QCOMPARE(activations, 0);

        coordinator.noteInputReleased();
        now += 499;
        coordinator.noteInputPressed();
        coordinator.noteInputReleased();
        now += 499;
        flushActivation();
        QCOMPARE(activations, 0);
        ++now;
        flushActivation();
        QCOMPARE(activations, 1);
    }
    void catalogSharesSnapshotsAndDoesNotTreatFailuresAsWindowExit()
    {
        qint64 now = 0;
        int calls = 0;
        bool fail = false;
        WindowCatalog catalog([&] {
            ++calls;
            if (fail) { throw std::runtime_error("enumeration failed"); }
            return QList<WindowInfo>{{1, QStringLiteral("Alpha")}};
        }, [&now] { return now; });
        QCOMPARE(catalog.windows().size(), 1);
        QCOMPARE(catalog.windows().size(), 1);
        QCOMPARE(calls, 1);
        now = 1499;
        QCOMPARE(catalog.windows().size(), 1);
        QCOMPARE(calls, 1);
        now = 1500;
        QCOMPARE(catalog.windows().size(), 1);
        QCOMPARE(calls, 2);
        fail = true;
        QVERIFY_EXCEPTION_THROWN(static_cast<void>(catalog.windows(true)), std::runtime_error);
        // The last successful snapshot is still valid inside its cache window.
        QCOMPARE(catalog.windows().first().title, QStringLiteral("Alpha"));
    }

    void snapshotDistinguishesInitialFailureFromSuccessfulEmptyEnumeration()
    {
        int calls = 0;
        WindowCatalog catalog([&]() -> QList<WindowInfo> {
            if (++calls == 1) { throw std::runtime_error("enumeration failed"); }
            return {};
        }, [] { return 0; });
        QSignalSpy failures(&catalog, &WindowCatalog::refreshFailed);

        const auto failed = catalog.snapshot();
        QVERIFY(!failed.available);
        QVERIFY(failed.windows.isEmpty());
        QCOMPARE(failures.size(), 1);
        QCOMPARE(failures.first().first().toString(), QStringLiteral("enumeration failed"));

        const auto empty = catalog.snapshot();
        QVERIFY(empty.available);
        QVERIFY(empty.windows.isEmpty());
        QVERIFY(catalog.snapshot().available);
        QCOMPARE(calls, 2);
        QCOMPARE(failures.size(), 1);
    }

    void snapshotRetriesFailedForcedRefreshAndPreservesEarlierResults()
    {
        int calls = 0;
        WindowCatalog catalog([&]() -> QList<WindowInfo> {
            if (++calls == 1) { return {{1, QStringLiteral("Alpha")}}; }
            if (calls == 2) { throw std::runtime_error("enumeration failed"); }
            return {{2, QStringLiteral("Beta")}};
        }, [] { return 0; });

        const auto first = catalog.snapshot();
        QVERIFY(first.available);
        const auto failed = catalog.snapshot(true);
        QVERIFY(!failed.available);
        QCOMPARE(catalog.windows().first().title, QStringLiteral("Alpha"));
        QVERIFY_EXCEPTION_THROWN(static_cast<void>(catalog.isWindowPresent(1)), std::runtime_error);
        QCOMPARE(calls, 2);

        const auto recovered = catalog.snapshot();
        QVERIFY(recovered.available);
        QCOMPARE(recovered.windows.size(), 1);
        QCOMPARE(recovered.windows.first().title, QStringLiteral("Beta"));
        QVERIFY(catalog.isWindowPresent(2));
        QCOMPARE(calls, 3);
        QCOMPARE(first.windows.size(), 1);
        QCOMPARE(first.windows.first().title, QStringLiteral("Alpha"));
        QCOMPARE(failed.windows.size(), 1);
        QCOMPARE(failed.windows.first().title, QStringLiteral("Alpha"));
    }

    void monitoringDeliversOneSnapshotOrOneFailurePerTick()
    {
        int calls = 0;
        WindowCatalog catalog([&]() -> QList<WindowInfo> {
            if (++calls == 2) { throw std::runtime_error("enumeration failed"); }
            return {{1, QStringLiteral("Alpha")}};
        }, [] { return 0; });
        QSignalSpy failures(&catalog, &WindowCatalog::refreshFailed);
        QList<WindowSnapshot> delivered;
        connect(&catalog, &WindowCatalog::refreshed, &catalog,
            [&](const WindowSnapshot& snapshot) { delivered.append(snapshot); });
        auto* timer = catalog.findChild<QTimer*>();
        QVERIFY(timer);

        QVERIFY(QMetaObject::invokeMethod(timer, "timeout"));
        QCOMPARE(delivered.size(), 1);
        QVERIFY(delivered.first().available);
        QCOMPARE(delivered.first().windows.size(), 1);
        QCOMPARE(delivered.first().windows.first().title, QStringLiteral("Alpha"));
        QVERIFY(failures.isEmpty());
        QCOMPARE(calls, 1);

        QVERIFY(QMetaObject::invokeMethod(timer, "timeout"));
        QCOMPARE(delivered.size(), 1);
        QCOMPARE(failures.size(), 1);
        QCOMPARE(calls, 2);
    }

    void cachedReadsDoNotExtendPresenceLifetime()
    {
        qint64 now = 0;
        int calls = 0;
        WindowCatalog catalog([&]() -> QList<WindowInfo> {
            if (++calls == 1) { return {{1, QStringLiteral("Alpha")}}; }
            return {};
        }, [&] { return now; });

        QCOMPARE(catalog.windows().size(), 1);
        now = 1499;
        QVERIFY(catalog.isWindowPresent(1));
        QCOMPARE(calls, 1);
        now = 2000;
        QVERIFY(!catalog.isWindowPresent(1));
        QCOMPARE(calls, 2);
    }

    void forcedRefreshSharesItsOwnPresenceDeadlineEvenOnFailure()
    {
        qint64 now = 0;
        int calls = 0;
        bool fail = false;
        WindowCatalog catalog([&]() -> QList<WindowInfo> {
            ++calls;
            if (fail) { throw std::runtime_error("enumeration failed"); }
            return {{1, QStringLiteral("Alpha")}};
        }, [&] { return now; });

        QVERIFY(catalog.isWindowPresent(1));
        now = 400;
        QCOMPARE(catalog.windows(true).size(), 1);
        now = 2000;
        QVERIFY(catalog.isWindowPresent(1));
        QCOMPARE(calls, 2);

        fail = true;
        now = 2100;
        QVERIFY_EXCEPTION_THROWN(static_cast<void>(catalog.windows(true)), std::runtime_error);
        fail = false;
        now = 4099;
        QVERIFY_EXCEPTION_THROWN(static_cast<void>(catalog.isWindowPresent(1)), std::runtime_error);
        QCOMPARE(calls, 3);
        now = 4100;
        QVERIFY(catalog.isWindowPresent(1));
        QCOMPARE(calls, 4);
    }

    void enablingMonitoringAgainKeepsThePendingTick()
    {
        WindowCatalog catalog([] { return QList<WindowInfo>{}; }, [] { return 0; });
        catalog.setMonitoring(true);
        const auto* timer = catalog.findChild<QTimer*>();
        QVERIFY(timer && timer->isActive());
        const int id = timer->timerId();
        catalog.setMonitoring(true);
        QCOMPARE(timer->timerId(), id);
        catalog.setMonitoring(false);
        QVERIFY(!timer->isActive());
    }

    void fortyReplicaChecksShareFiveAccountSnapshotAndObserveExit()
    {
        qint64 now = 0;
        int calls = 0;
        QList<WindowInfo> sources;
        for (std::uintptr_t hwnd = 1; hwnd <= 5; ++hwnd) {
            sources.append({hwnd, QString::number(hwnd)});
        }
        WindowCatalog catalog([&] { ++calls; return sources; }, [&] { return now; });
        for (int replica = 0; replica < 40; ++replica) {
            now = replica * 40; // Staggered timers still share one snapshot.
            QVERIFY(catalog.isWindowPresent(1 + replica % 5));
        }
        QCOMPARE(calls, 1);
        sources.removeFirst();
        now = 2000;
        for (int replica = 0; replica < 40; ++replica) {
            const std::uintptr_t hwnd = 1 + replica % 5;
            QCOMPARE(catalog.isWindowPresent(hwnd), hwnd != 1);
        }
        QCOMPARE(calls, 2);
        sources.append({6, QStringLiteral("New account")});
        static_cast<void>(catalog.windows(true));
        QVERIFY(catalog.isWindowPresent(6));
        QCOMPARE(calls, 3); // Manual refresh takes effect immediately.
    }

    void presenceChecksShareFailuresAndRecoverWithoutUsingStaleAbsence()
    {
        qint64 now = 0;
        int calls = 0;
        bool fail = true;
        WindowCatalog catalog([&]() -> QList<WindowInfo> {
            ++calls;
            if (fail) { throw std::runtime_error("enumeration failed"); }
            return {};
        }, [&] { return now; });
        for (int replica = 0; replica < 40; ++replica) {
            QVERIFY_EXCEPTION_THROWN(static_cast<void>(catalog.isWindowPresent(1)), std::runtime_error);
        }
        QCOMPARE(calls, 1);
        fail = false;
        now = 2000;
        QVERIFY(!catalog.isWindowPresent(1));
        QCOMPARE(calls, 2);
        fail = true;
        QVERIFY_EXCEPTION_THROWN(static_cast<void>(catalog.windows(true)), std::runtime_error);
        // A failed UI refresh must not turn a previous empty result into proof
        // that a newly bound source has exited.
        for (int replica = 0; replica < 40; ++replica) {
            QVERIFY_EXCEPTION_THROWN(static_cast<void>(catalog.isWindowPresent(1)), std::runtime_error);
        }
        QCOMPARE(calls, 3);
        fail = false;
        static_cast<void>(catalog.windows(true));
        QVERIFY(!catalog.isWindowPresent(1));
        QCOMPARE(calls, 4);
    }
};
QTEST_GUILESS_MAIN(ArchitectureServicesTest)
#include "architecture_services_test.moc"
