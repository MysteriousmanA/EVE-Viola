#include "ui/replica_restore_coordinator.h"

#include <optional>
#include <utility>

#include <QComboBox>
#include <QCoreApplication>
#include <QJsonObject>
#include <QScopedValueRollback>
#include <QSet>
#include <QTimer>
#include <QUuid>

#include "features/color_rule/logic_binding_plan.h"
#include "features/color_rule/logic_replica_plan.h"
#include "features/replica/replica_controller.h"
#include "features/replica/replica_restore_plan.h"
#include "features/replica/statistics_coordinator.h"
#include "platform/window_catalog.h"
#include "runtime/runtime_logger.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

namespace {

constexpr int kRegionRestoreRetryIntervalMs = 1000;
constexpr int kRegionRestoreRetryCount = 5;

void setSourceManaged(ReplicaRow* row, bool managed)
{
    if (!row) { return; }
    row->sourceCombo()->setEnabled(!managed);
    row->sourceCombo()->setToolTip(managed ? QStringLiteral("源窗口由逻辑列表统一管理")
                                         : QStringLiteral("选择该小窗绑定的 EVE 窗口"));
}

} // namespace

ReplicaRestoreCoordinator::ReplicaRestoreCoordinator(
    Settings config, ReplicaController& replicaController,
    const QHash<ReplicaId, ReplicaWindow*>& windows, const QHash<ReplicaId, ReplicaRow*>& rows,
    const QWidget& host, CreateReplica createReplica)
    : config_(config)
    , replicaController_(replicaController)
    , windows_(windows)
    , rows_(rows)
    , host_(host)
    , createReplica_(std::move(createReplica))
{
}

void ReplicaRestoreCoordinator::restoreWorkspace(
    StatisticsCoordinator& statistics, const WindowSnapshot& snapshot, bool rebuild)
{
    // Closing old windows pumps queued callbacks. Keep them from seeing a
    // partially rebuilt workspace when they try to synchronize bindings.
    const QScopedValueRollback restoring(restoring_, rebuild || restoring_);
    if (rebuild) {
        replicaController_.clearDormant();
        const auto oldWindows = windows_.values();
        for (auto* window : oldWindows) {
            window->close();
        }
        QCoreApplication::processEvents();
    }

    // Never rewrite saved binding identities using an unverified source list.
    if (snapshot.available) {
        config_.replicas = synchronizeBindings(config_.replicas, snapshot.windows, false, true);
    }
    {
        const QScopedValueRollback applying(restoring_, true);
        emit aboutToRestoreReplicas();
        statistics.stop();
        restoreConfigured(snapshot);
        statistics.start();
    }
    emit replicasRestored();
    emit workspaceRestored();
}

void ReplicaRestoreCoordinator::synchronizeLiveBindings(const WindowSnapshot& snapshot, bool createMissing)
{
    if (!snapshot.available) {
        // Selection and creation need verified sources. Local edits must still
        // release rows, even when deleting the last binding stops monitoring.
        createOnRecovery_ = !config_.logicBindings.isEmpty() && (createOnRecovery_ || createMissing);
        const auto templates = logicRegionTemplates(config_.regionPresets, config_.colorTolerances);
        QSet<QString> managed;
        for (const auto& binding : config_.logicBindings) {
            if (!binding.enabled) { continue; }
            const auto plan = planLogicBinding(binding, config_.colorRules, templates, 1);
            if (!plan.error.isEmpty()) { continue; }
            for (const auto& window : plan.windows) { managed.insert(window.id); }
        }
        for (const auto id : replicaController_.ids()) {
            setSourceManaged(rows_.value(id), managed.contains(replicaController_.desiredConfig(id).id));
        }
        emit bindingsApplied();
        return;
    }
    const bool deferred = std::exchange(createOnRecovery_, false);
    const bool create = createMissing || deferred;
    const auto previousBindings = deferred ? config_.logicBindings : QList<LogicBindingConfig>{};
    auto synchronized = synchronizeBindings(replicaController_.snapshot(), snapshot.windows, true, create);
    const bool changed = deferred && (previousBindings != config_.logicBindings || synchronized != config_.replicas);
    if (create) { config_.replicas = std::move(synchronized); }
    if (changed) { emit deferredBindingsRestored(); }
}

QList<ReplicaConfig> ReplicaRestoreCoordinator::synchronizeBindings(
    const QList<ReplicaConfig>& replicas, const QList<WindowInfo>& sources, bool materialize, bool createMissing)
{
    const auto configurations = replicas;

    QMultiHash<QString, WindowInfo> activeSources;
    for (auto it = windows_.cbegin(); it != windows_.cend(); ++it) {
        if (it.value()) {
            if (const auto source = it.value()->source()) {
                activeSources.insert(replicaController_.desiredConfig(it.key()).id, *source);
            }
        }
    }
    auto plan = planLogicReplicas(configurations, config_.logicBindings, config_.colorRules,
        logicRegionTemplates(config_.regionPresets, config_.colorTolerances), sources, activeSources,
        QPoint(host_.x() + host_.width() + 18, host_.y() + 40),
        createMissing);
    config_.logicBindings = std::move(plan.bindings);
    if (!materialize) { return std::move(plan.configurations); }

    // Source and region changes emit synchronous signals while this batch is
    // still being applied. Refresh bindings only after the batch is complete.
    const QScopedValueRollback restoring(restoring_, true);

    QHash<QString, ReplicaId> activeIds;
    for (const auto id : replicaController_.ids()) {
        if (auto* window = windows_.value(id); window && window->isClosing()) { continue; }
        const auto configId = replicaController_.desiredConfig(id).id;
        activeIds.insert(configId, id);
        setSourceManaged(rows_.value(id), plan.required.contains(configId));
    }
    const auto oldDormant = replicaController_.dormantConfigs();
    const auto restore = planLogicReplicaRestore(plan,
        QSet<QString>(activeIds.keyBegin(), activeIds.keyEnd()), oldDormant,
        config_.restoreWindowsWithGame, createMissing);

    for (auto it = plan.required.cbegin(); it != plan.required.cend(); ++it) {
        const auto id = it.key();
        const auto& config = it.value();
        const auto active = activeIds.constFind(id);
        if (active == activeIds.cend()) { continue; }
        const auto replicaId = active.value();
        replicaController_.setDesiredConfig(replicaId, config);
        auto* window = windows_.value(replicaId, nullptr);
        if (!window) { continue; }
        window->setStatisticsColors(config.statisticsColors);
        const auto selected = plan.selectedSources.constFind(id);
        if (selected != plan.selectedSources.cend()) {
            const auto current = window->source();
            if (!current || current->hwnd != selected->hwnd) {
                window->selectSource(selected.value());
                if (config.capturedRegion.isValid() && !config.capturedRegion.isEmpty()) {
                    window->setCapturedRegion(config.capturedRegion);
                }
            }
        } else {
            const auto current = window->source();
            if (current && (config.sourceTitle.isEmpty() || current->title != config.sourceTitle)) {
                window->selectSource(WindowInfo{});
            }
            if (!window->source()) {
                if (auto* row = rows_.value(replicaId, nullptr)) { row->setSourceTitle(config.sourceTitle); }
            }
        }
    }

    if (restore.dormant != oldDormant) {
        replicaController_.clearDormant();
        for (const auto& config : restore.dormant) { replicaController_.appendDormant(config); }
    }
    for (const auto& config : restore.toRestore) { restoreReplica(config, sources); }
    emit bindingsApplied();
    return std::move(plan.configurations);
}

void ReplicaRestoreCoordinator::restorePending(const QList<WindowInfo>& available)
{
    if (!config_.restoreWindowsWithGame || stopped_ || restoring_) {
        return;
    }
    // Source-selection signals refresh logic bindings synchronously. Defer that
    // work until the whole batch has been restored, not a partial snapshot.
    {
        const QScopedValueRollback restoring(restoring_, true);
        const auto ready = replicaController_.takeDormantMatching([&available](const ReplicaConfig& config) {
            return findReplicaRestoreSource(available, config.sourceTitle) != nullptr;
        });
        for (const auto& config : ready) {
            restoreReplica(config, available);
        }
        const auto ids = replicaController_.ids();
        for (const auto id : ids) {
            ReplicaWindow* window = windows_.value(id);
            if (window == nullptr || window->source().has_value()) {
                continue;
            }
            const ReplicaConfig desired = replicaController_.desiredConfig(id);
            if (desired.sourceTitle.isEmpty()) {
                continue;
            }
            const auto* candidate = findReplicaRestoreSource(
                available, desired.sourceTitle);
            if (candidate == nullptr) {
                continue;
            }
            window->selectSource(*candidate);
            if (!window->source().has_value()) {
                continue;
            }
            if (desired.capturedRegion.isValid() && !desired.capturedRegion.isEmpty()) {
                window->setCapturedRegion(desired.capturedRegion);
                if (auto* row = rows_.value(id); row && !desired.regionPresetName.isEmpty()) {
                    row->setCurrentRegionPresetName(desired.regionPresetName);
                }
            }
            if (desired.size.isValid() && !desired.size.isEmpty()) {
                window->resize(desired.size);
            }
            window->moveTo(desired.position);
            if (auto* row = rows_.value(id); row != nullptr) {
                row->setVisibilityChecked(desired.visible);
            }
            if (desired.capturedRegion.isValid() && !desired.capturedRegion.isEmpty()
                && window->capturedRegion() != std::optional<QRect>(desired.capturedRegion)) {
                QTimer::singleShot(
                    kRegionRestoreRetryIntervalMs,
                    this,
                    [this, id] {
                        retryReplicaRegionRestore(id, kRegionRestoreRetryCount);
                    });
            }
        }
    }
    emit replicasRestored();
}

void ReplicaRestoreCoordinator::retryReplicaRegionRestore(ReplicaId id, int remainingAttempts)
{
    const QScopedValueRollback restoring(restoring_, true);
    if (remainingAttempts <= 0 || stopped_) {
        return;
    }
    ReplicaWindow* window = windows_.value(id);
    const ReplicaConfig desired = replicaController_.desiredConfig(id);
    if (window == nullptr || !window->source().has_value()
        || !desired.capturedRegion.isValid() || desired.capturedRegion.isEmpty()) {
        return;
    }
    window->setCapturedRegion(desired.capturedRegion);
    if (auto* row = rows_.value(id); row && !desired.regionPresetName.isEmpty()) {
        row->setCurrentRegionPresetName(desired.regionPresetName);
    }
    if (window->capturedRegion() == std::optional<QRect>(desired.capturedRegion)) {
        window->moveTo(desired.position);
        return;
    }
    QTimer::singleShot(
        kRegionRestoreRetryIntervalMs,
        this,
        [this, id, remainingAttempts] {
            retryReplicaRegionRestore(id, remainingAttempts - 1);
        });
}

ReplicaWindow* ReplicaRestoreCoordinator::restoreReplica(
    const ReplicaConfig& config,
    const QList<WindowInfo>& availableWindows,
    const WindowInfo* sourceOverride,
    bool useDefaultPosition)
{
    const QScopedValueRollback restoring(restoring_, true);
    auto* window = createReplica_(availableWindows);
    const QPoint defaultPosition = window->pos();
    auto desiredConfig = config;
    if (desiredConfig.id.isEmpty() || useDefaultPosition) {
        desiredConfig.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    window->setWheelZoomLocked(config_.lockedReplicaSizeIds.contains(desiredConfig.id));
    replicaController_.setDesiredConfig(window->replicaId(), desiredConfig);
    auto* row = rows_.value(window->replicaId());
    if (row == nullptr) {
        return nullptr;
    }
    for (const auto& binding : config_.logicBindings) {
        const auto prefix = QStringLiteral("logic:%1:").arg(binding.id);
        if (config.id.startsWith(prefix)) {
            setSourceManaged(row, true);
            break;
        }
    }
    // Do not let a half-restored window enter the capture worker.
    window->setStatisticsInterval(kStatisticsIntervalDisabledMs);
    window->setStatisticsColors(config.statisticsColors);
    if (sourceOverride != nullptr) {
        window->selectSource(*sourceOverride);
    } else if (!config.sourceTitle.isEmpty()) {
        if (const auto* candidate = findReplicaRestoreSource(
                availableWindows, config.sourceTitle)) {
            window->selectSource(*candidate);
        }
    }
    if (config.capturedRegion.isValid() && !config.capturedRegion.isEmpty()) {
        window->setCapturedRegion(config.capturedRegion);
    }
    if (!config.regionPresetName.isEmpty()) { row->setCurrentRegionPresetName(config.regionPresetName); }
    row->setVisibilityChecked(config.visible);
    row->setCollapsed(config.collapsed);
    if (config.size.isValid() && !config.size.isEmpty()) {
        window->resize(config.size);
    }
    window->moveTo(useDefaultPosition ? defaultPosition : config.position);
    window->setStatisticsInterval(config.statisticsIntervalMs);
    auto restored = replicaController_.desiredConfig(window->replicaId());
    if (window->source()) { restored.sourceTitle = window->source()->title; }
    restored.position = window->pos();
    restored.regionPresetName = row->currentRegionPresetName();
    restored.size = window->size();
    restored.colorLogicSlotRule[0] = window->colorLogicSlotRule(1);
    restored.colorLogicSlotRule[1] = window->colorLogicSlotRule(2);
    restored.colorLogicEnabled = window->colorLogicEnabled();
    restored.activeColorLogicSlot = window->activeColorLogicSlot();
    replicaController_.setDesiredConfig(window->replicaId(), restored);
    if (window->source().has_value()
        && config.capturedRegion.isValid() && !config.capturedRegion.isEmpty()
        && window->capturedRegion() != std::optional<QRect>(config.capturedRegion)) {
        QTimer::singleShot(
            kRegionRestoreRetryIntervalMs,
            this,
            [this, id = window->replicaId()] {
                retryReplicaRegionRestore(id, kRegionRestoreRetryCount);
            });
    }
    emit replicasRestored();
    return window;
}

void ReplicaRestoreCoordinator::restoreConfigured(const WindowSnapshot& snapshot)
{
    const QList<ReplicaConfig> configured = config_.replicas;
    // Restore the saved layout even on startup failure, without selecting stale handles.
    const auto available = snapshot.available ? snapshot.windows : QList<WindowInfo>{};
    const auto plan = planReplicaRestore(configured, available, config_.restoreWindowsWithGame);
    RuntimeLogger::writeEvent(QStringLiteral("replica_restore_plan"), QJsonObject{
        {QStringLiteral("configured_count"), static_cast<int>(configured.size())},
        {QStringLiteral("source_count"), static_cast<int>(available.size())},
        {QStringLiteral("active_count"), static_cast<int>(plan.active.size())},
        {QStringLiteral("pending_count"), static_cast<int>(plan.dormant.size())},
    });
    for (const auto& replicaConfig : plan.dormant) {
        RuntimeLogger::writeEvent(QStringLiteral("replica_restore_pending"), QJsonObject{
            {QStringLiteral("config_id"), replicaConfig.id},
            {QStringLiteral("source_title"), replicaConfig.sourceTitle},
            {QStringLiteral("reason"), snapshot.available ? QStringLiteral("source_missing_or_ambiguous")
                                                         : QStringLiteral("enumeration_failed")},
        });
        replicaController_.appendDormant(replicaConfig);
    }
    for (const auto& replicaConfig : plan.active) {
        restoreReplica(replicaConfig, available);
    }
}
