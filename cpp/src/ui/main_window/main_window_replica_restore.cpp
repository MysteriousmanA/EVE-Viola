#include "ui/main_window.h"

#include <optional>
#include <QCoreApplication>
#include <QComboBox>
#include <QScopedValueRollback>
#include <QTimer>
#include <QUuid>
#include "features/region_preset/preset_service.h"
#include "platform/window_catalog.h"
#include "runtime/runtime_logger.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

namespace {

inline constexpr int kRegionRestoreRetryIntervalMs = 1000;
inline constexpr int kRegionRestoreRetryCount = 5;

} // namespace

void MainWindow::rebuildReplicas()
{
    {
        // Closing old windows pumps queued callbacks. Keep those callbacks from
        // synchronizing bindings against a partially rebuilt set of replicas.
        const QScopedValueRollback restoring(restoringReplicas_, true);
        replicaController_.clearDormant();
        const auto windows = windows_.values();
        for (auto* window : windows) {
            window->close();
        }
        QCoreApplication::processEvents();
        config_.replicas = synchronizeLogicBindingReplicas(config_.replicas, false);
        restoreConfiguredReplicas();
        config_.replicas = synchronizeLogicBindingReplicas(replicaController_.snapshot(), true);
    }
    refreshLogicBindings();
    schedulePersistReplicas();
    refreshReplicaFilters();
    refreshReplicaGroups();
}

void MainWindow::setupGameRestoreMonitoring()
{
    windowCatalog_->setMonitoring(config_.restoreWindowsWithGame
        || config_.pagePartition.onlyShowWhenEveDetected || !config_.logicBindings.isEmpty());
    if (config_.restoreWindowsWithGame) {
        QTimer::singleShot(0, this, &MainWindow::restorePendingGameWindows);
    }
}

void MainWindow::restorePendingGameWindows()
{
    if (!config_.restoreWindowsWithGame || closing_ || restoringReplicas_) {
        return;
    }
    QList<WindowInfo> available;
    try {
        available = windowCatalog_->windows();
    } catch (const NativeException&) {
        return;
    }
    // Source-selection signals refresh logic bindings synchronously. Defer that
    // work until the whole batch has been restored, not a partial snapshot.
    {
        const QScopedValueRollback restoring(restoringReplicas_, true);
        for (const auto& config : PresetService::takeRestorable(replicaController_, available)) {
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
            const auto* candidate = PresetService::findSource(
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
    refreshColorLogicWindows();
}

void MainWindow::retryReplicaRegionRestore(ReplicaId id, int remainingAttempts)
{
    const QScopedValueRollback restoring(restoringReplicas_, true);
    if (remainingAttempts <= 0 || closing_) {
        return;
    }
    ReplicaWindow* window = windows_.value(id);
    const ReplicaConfig desired = replicaController_.desiredConfig(id);
    if (window == nullptr || !window->source().has_value()
        || !desired.capturedRegion.isValid() || desired.capturedRegion.isEmpty()) {
        return;
    }
    window->setCapturedRegion(desired.capturedRegion);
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

ReplicaWindow* MainWindow::restoreReplica(
    const ReplicaConfig& config,
    const QList<WindowInfo>& availableWindows,
    const WindowInfo* sourceOverride,
    bool useDefaultPosition)
{
    const QScopedValueRollback restoring(restoringReplicas_, true);
    auto* window = createReplica(availableWindows);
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
            row->sourceCombo()->setEnabled(false);
            row->sourceCombo()->setToolTip(QStringLiteral("源窗口由逻辑列表统一管理"));
            break;
        }
    }
    // Do not let a half-restored window enter the capture worker.
    window->setStatisticsInterval(kStatisticsIntervalDisabledMs);
    row->setStatisticsColors(config.statisticsColors);
    window->setStatisticsColors(config.statisticsColors);
    if (sourceOverride != nullptr) {
        window->selectSource(*sourceOverride);
    } else if (!config.sourceTitle.isEmpty()) {
        if (const auto* candidate = PresetService::findSource(
                availableWindows, config.sourceTitle)) {
            window->selectSource(*candidate);
        }
    }
    if (config.capturedRegion.isValid() && !config.capturedRegion.isEmpty()) {
        window->setCapturedRegion(config.capturedRegion);
    }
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
    refreshColorLogicWindows();
    return window;
}

void MainWindow::restoreConfiguredReplicas()
{
    {
        const QScopedValueRollback restoring(restoringReplicas_, true);
        if (persistTimer_ != nullptr) {
            persistTimer_->stop();
        }
        if (statisticsCoordinator_ != nullptr) {
            statisticsCoordinator_->stop();
        }
        const QList<ReplicaConfig> configured = config_.replicas;
        QList<WindowInfo> available;
        if (!configured.isEmpty()) {
            try {
                available = windowCatalog_->windows();
            } catch (const NativeException&) {
            }
        }
        const auto plan = PresetService::planRestore(configured, available, config_.restoreWindowsWithGame);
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
                {QStringLiteral("reason"), QStringLiteral("source_missing_or_ambiguous")},
            });
            replicaController_.appendDormant(replicaConfig);
        }
        for (const auto& replicaConfig : plan.active) {
            restoreReplica(replicaConfig, available);
        }
        if (statisticsCoordinator_ != nullptr) {
            statisticsCoordinator_->start();
        }
    }
    refreshColorLogicWindows();
    refreshSummary();
}
