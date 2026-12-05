#include "ui/main_window.h"
#include "config/logic_binding_keys.h"
#include "features/color_rule/logic_replica_plan.h"
#include "ui/logic_binding_runtime.h"
#include "ui/pages/logic_list/logic_list_page.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"
#include "platform/window_catalog.h"
#include <QComboBox>
#include <QHash>
#include <QScopedValueRollback>
#include <QSet>
#include <utility>

QWidget* MainWindow::buildLogicListPage()
{
    logicListPage_ = new LogicListPage;
    const auto changed = [this] {
        // Withdraw sampling before the event loop can dispatch another batch.
        refreshLogicBindings(false, true);
        schedulePersistReplicas();
        setupGameRestoreMonitoring();
    };
    connect(logicListPage_, &LogicListPage::addForSourcesRequested, this,
        [this, changed](int number, const QList<WindowInfo>& sources) {
            const auto before = config_.logicBindings.size();
            auto owners = logicBindingOwners(config_.logicBindings);
            for (const auto& source : sources) {
                const LogicBindingKey key{number, logicAccountKey(source.title, source.processName)};
                if (source.title.isEmpty() || owners.contains(key)) { continue; }
                owners.insert(key, config_.logicBindings.size());
                LogicBindingConfig binding;
                binding.ruleNumber = number;
                binding.sourceTitle = source.title;
                binding.sourceProcessName = source.processName;
                config_.logicBindings.append(binding);
            }
            if (config_.logicBindings.size() != before) { changed(); }
        });
    connect(logicListPage_, &LogicListPage::removeRequested, this, [this, changed](const QString& id) {
        config_.logicBindings.removeIf([&](const auto& binding) { return binding.id == id; }); changed();
    });
    connect(logicListPage_, &LogicListPage::sourceChanged, this,
        [this, changed](const QString& id, const WindowInfo& source) {
            const auto owners = logicBindingOwners(config_.logicBindings);
            for (auto& binding : config_.logicBindings) {
                if (binding.id != id) { continue; }
                const LogicBindingKey key{binding.ruleNumber, logicAccountKey(source.title, source.processName)};
                if (owners.contains(key)) { return; }
                binding.sourceTitle = source.title;
                binding.sourceProcessName = source.processName;
                changed();
                return;
            }
        });
    connect(logicListPage_, &LogicListPage::enabledChanged, this,
        [this, changed](const QString& id, bool enabled) {
            for (auto& binding : config_.logicBindings) { if (binding.id == id) { binding.enabled = enabled; break; } }
            changed();
        });
    connect(logicListPage_, &LogicListPage::refreshRequested, this, [this] { refreshLogicBindings(true); });
    return logicListPage_;
}

QList<ReplicaConfig> MainWindow::synchronizeLogicBindingReplicas(
    const QList<ReplicaConfig>& replicas, bool materialize, bool createMissing)
{
    const auto configurations = replicas;
    QList<WindowInfo> sources;
    try {
        if (windowCatalog_) { sources = windowCatalog_->windows(); }
    } catch (const NativeException&) {
    }

    QMultiHash<QString, WindowInfo> activeSources;
    for (auto it = windows_.cbegin(); it != windows_.cend(); ++it) {
        if (it.value()) {
            if (const auto source = it.value()->source()) {
                activeSources.insert(replicaController_.desiredConfig(it.key()).id, *source);
            }
        }
    }
    auto plan = planLogicReplicas(configurations, config_.logicBindings, config_.colorRules,
        colorLogicTemplates(), sources, activeSources, QPoint(x() + width() + 18, y() + 40),
        createMissing);
    config_.logicBindings = std::move(plan.bindings);
    if (!materialize) { return std::move(plan.configurations); }

    // Source and region changes emit synchronous signals while this batch is
    // still being applied. Refresh bindings only after the batch is complete.
    const QScopedValueRollback restoring(restoringReplicas_, true);

    QHash<QString, ReplicaId> activeIds;
    for (const auto id : replicaController_.ids()) {
        if (auto* window = windows_.value(id); window && window->isClosing()) { continue; }
        const auto configId = replicaController_.desiredConfig(id).id;
        activeIds.insert(configId, id);
        if (auto* row = rows_.value(id, nullptr)) {
            const bool managed = plan.required.contains(configId);
            row->sourceCombo()->setEnabled(!managed);
            row->sourceCombo()->setToolTip(managed ? QStringLiteral("源窗口由逻辑列表统一管理")
                : QStringLiteral("选择该小窗绑定的 EVE 窗口"));
        }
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
        if (auto* row = rows_.value(replicaId, nullptr)) {
            if (row->statisticsColors() != config.statisticsColors) { row->setStatisticsColors(config.statisticsColors); }
            row->sourceCombo()->setEnabled(false);
            row->sourceCombo()->setToolTip(QStringLiteral("源窗口由逻辑列表统一管理"));
        }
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
    refreshReplicaFilters();
    refreshReplicaGroups();
    return std::move(plan.configurations);
}

void MainWindow::refreshLogicBindings(bool force, bool createMissing)
{
    if (restoringReplicas_ || refreshingLogicBindings_ || closing_ || !logicListPage_ || !windowCatalog_) { return; }
    const QScopedValueRollback guard(refreshingLogicBindings_, true);
    QList<WindowInfo> sources;
    try { sources = windowCatalog_->windows(force); } catch (const NativeException&) {}
    auto synchronized = synchronizeLogicBindingReplicas(replicaController_.snapshot(), true, createMissing);
    if (createMissing) { config_.replicas = std::move(synchronized); }
    QHash<QString, ReplicaWindow*> replicas;
    for (const auto id : replicaController_.ids()) {
        auto* window = windows_.value(id, nullptr);
        const auto config = replicaController_.desiredConfig(id);
        if (window && !config.id.isEmpty()) { replicas.insert(config.id, window); }
    }
    auto effectiveBindings = config_.logicBindings;
    for (auto& binding : effectiveBindings) {
        if (disabledColorLogicAccounts_.contains(binding.sourceTitle)) { binding.enabled = false; }
    }
    logicBindingRuntime_->configure(config_.colorRules, effectiveBindings,
        colorLogicTemplates(), sources, replicas, force);
    logicListPage_->setConfiguration(config_.colorRules, config_.logicBindings, sources,
        logicBindingRuntime_->statuses());
}
