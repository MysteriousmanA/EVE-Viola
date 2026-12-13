#include "ui/replica_restore_coordinator.h"

#include <optional>
#include <utility>

#include <QComboBox>
#include <QHash>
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
#include "ui/replica_lifecycle_coordinator.h"
#include "ui/replica_registry.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

namespace {

constexpr int kRegionRestoreRetryIntervalMs = 1000;
constexpr int kRegionRestoreRetryCount = 5;

void restoreRegionPreset(ReplicaRow* row, const ReplicaConfig& config)
{
    if (row) { row->restoreRegionPreset(config); }
}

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
    ReplicaLifecycleCoordinator& lifecycle, const QWidget& host)
    : config_(config)
    , replicaController_(replicaController)
    , lifecycle_(lifecycle)
    , host_(host)
{
}

void ReplicaRestoreCoordinator::restoreWorkspace(
    StatisticsCoordinator& statistics, const WindowSnapshot& snapshot, bool rebuild)
{
    // Closing old windows can emit signals before the new workspace is ready.
    const QScopedValueRollback restoring(restoring_, rebuild || restoring_);
    if (rebuild) {
        lifecycle_.clearWorkspace();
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
            const auto configId = replicaController_.desiredConfig(id).id;
            setSourceManaged(lifecycle_.registry().row(id), managed.contains(configId));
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

bool ReplicaRestoreCoordinator::tryBindings(const WindowSnapshot& snapshot,
    QList<LogicBindingConfig> proposed, const std::function<bool()>& activate)
{
    if (!snapshot.available || stopped_ || restoring_) { return false; }
    const QScopedValueRollback restoring(restoring_, true);
    const auto& registry = lifecycle_.registry();
    struct LiveState {
        ReplicaId id;
        ReplicaConfig desired;
        std::optional<WindowInfo> source;
        std::optional<QRect> region;
        QMargins margins;
        QList<PixelColorTarget> colors;
        QRect geometry;
        std::optional<ReplicaWindow::UnboundSourceState> unbound;
        bool managed;
    };
    QList<LiveState> live;
    for (const auto id : replicaController_.ids()) {
        const auto* window = registry.window(id);
        const auto* row = registry.row(id);
        if (!window || !row || window->isClosing()) { continue; }
        live.append({id, replicaController_.desiredConfig(id), window->source(), window->capturedRegion(),
            window->displayMargins(), window->statisticsColors(), window->geometry(),
            window->unboundSourceState(), !row->sourceCombo()->isEnabledTo(row)});
    }
    const auto dormant = replicaController_.dormantConfigs();
    const auto previous = std::exchange(config_.logicBindings, std::move(proposed));
    QList<ReplicaId> created;
    auto next = synchronizeBindings(replicaController_.snapshot(), snapshot.windows, true, true, &created);
    if (activate()) {
        config_.replicas = std::move(next);
        createOnRecovery_ = false;
        emit bindingsApplied();
        return true;
    }

    // The saved layout and deferred recovery request are still untouched. Retire
    // only windows created by this attempt, including failed thumbnail hosts.
    config_.logicBindings = previous;
    lifecycle_.retireReplicas(created);
    replicaController_.clearDormant();
    for (const auto& config : dormant) { replicaController_.appendDormant(config); }
    for (const auto& state : std::as_const(live)) {
        auto* window = registry.window(state.id);
        auto* row = registry.row(state.id);
        if (!window || !row || window->isClosing()) { continue; }
        if (state.unbound && (window->unboundSourceState() != state.unbound
            || replicaController_.desiredConfig(state.id).sourceTitle != state.desired.sourceTitle)) {
            window->restoreUnboundSource(*state.unbound);
            row->setSourceTitle(state.desired.sourceTitle);
        } else if (state.source && (!window->source() || window->source()->hwnd != state.source->hwnd)) {
            window->selectSourceFull(*state.source);
            if (state.region) { window->setCapturedRegion(*state.region); }
        }
        window->setStatisticsColors(state.colors);
        window->setDisplayMargins(state.margins);
        if (window->geometry() != state.geometry) { window->setGeometry(state.geometry); }
        replicaController_.setDesiredConfig(state.id, state.desired);
        restoreRegionPreset(row, state.desired);
        setSourceManaged(row, state.managed);
    }
    return false;
}

QList<ReplicaConfig> ReplicaRestoreCoordinator::synchronizeBindings(
    const QList<ReplicaConfig>& replicas, const QList<WindowInfo>& sources, bool materialize,
    bool createMissing, QList<ReplicaId>* created)
{
    const auto configurations = replicas;
    const auto& registry = lifecycle_.registry();

    QMultiHash<QString, WindowInfo> activeSources;
    for (const auto* window : registry.windows()) {
        if (const auto source = window->source()) {
            activeSources.insert(replicaController_.desiredConfig(window->replicaId()).id, *source);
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
        if (auto* window = registry.window(id); window && window->isClosing()) { continue; }
        const auto configId = replicaController_.desiredConfig(id).id;
        activeIds.insert(configId, id);
        setSourceManaged(registry.row(id), plan.required.contains(configId));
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
        auto* window = registry.window(replicaId);
        if (!window) { continue; }
        window->setStatisticsColors(config.statisticsColors);
        const auto selected = plan.selectedSources.constFind(id);
        if (selected != plan.selectedSources.cend()) {
            const auto current = window->source();
            if (!current || current->hwnd != selected->hwnd) {
                window->selectBindingSource(selected.value(), config.capturedRegion, created != nullptr);
                if (config.capturedRegion.isValid() && !config.capturedRegion.isEmpty()) {
                    restoreRegionPreset(registry.row(replicaId), config);
                }
            }
        } else {
            const auto current = window->source();
            if (current && (config.sourceTitle.isEmpty() || current->title != config.sourceTitle)) {
                window->selectSource(WindowInfo{});
            }
            if (!window->source()) {
                if (auto* row = registry.row(replicaId)) { row->setSourceTitle(config.sourceTitle); }
            }
        }
    }

    if (restore.dormant != oldDormant) {
        replicaController_.clearDormant();
        for (const auto& config : restore.dormant) { replicaController_.appendDormant(config); }
    }
    for (const auto& config : restore.toRestore) {
        auto* window = restoreReplica(config, sources);
        if (created && window) { created->append(window->replicaId()); }
    }
    if (!created) { emit bindingsApplied(); }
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
        const auto& registry = lifecycle_.registry();
        const auto ids = replicaController_.ids();
        for (const auto id : ids) {
            ReplicaWindow* window = registry.window(id);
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
                restoreRegionPreset(registry.row(id), desired);
            }
            if (desired.size.isValid() && !desired.size.isEmpty()) {
                window->resize(desired.size);
            }
            window->moveTo(desired.position);
            if (auto* row = registry.row(id); row != nullptr) {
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
    const auto& registry = lifecycle_.registry();
    ReplicaWindow* window = registry.window(id);
    if (!window || !window->source()) { return; }
    const ReplicaConfig desired = replicaController_.desiredConfig(id);
    if (!desired.capturedRegion.isValid() || desired.capturedRegion.isEmpty()) {
        return;
    }
    window->setCapturedRegion(desired.capturedRegion);
    restoreRegionPreset(registry.row(id), desired);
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

ReplicaWindow* ReplicaRestoreCoordinator::duplicateReplica(ReplicaId id, const QList<WindowInfo>& available)
{
    const auto* original = lifecycle_.registry().window(id);
    if (!original || !replicaController_.contains(id)) { return nullptr; }
    auto config = replicaController_.desiredConfig(id);
    // Give the copy a fresh identity and release any managed source binding.
    config.id.clear();
    const auto source = original->source();
    return restoreReplica(config, available, source ? &*source : nullptr, true);
}

ReplicaWindow* ReplicaRestoreCoordinator::restoreReplica(
    const ReplicaConfig& config,
    const QList<WindowInfo>& availableWindows,
    const WindowInfo* sourceOverride,
    bool useDefaultPosition)
{
    const QScopedValueRollback restoring(restoring_, true);
    auto* window = lifecycle_.create(availableWindows);
    if (!window) { return nullptr; }
    const QPoint defaultPosition = window->pos();
    auto desiredConfig = config;
    if (desiredConfig.id.isEmpty() || useDefaultPosition) {
        desiredConfig.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    window->setWheelZoomLocked(config_.lockedReplicaSizeIds.contains(desiredConfig.id));
    replicaController_.setDesiredConfig(window->replicaId(), desiredConfig);
    auto* row = lifecycle_.registry().row(window->replicaId());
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
        } else {
            row->setSourceTitle(config.sourceTitle);
        }
    }
    if (config.capturedRegion.isValid() && !config.capturedRegion.isEmpty()) {
        window->setCapturedRegion(config.capturedRegion);
    }
    restoreRegionPreset(row, config);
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
    row->writeRegionPreset(restored);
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
