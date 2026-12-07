#include "ui/main_window.h"
#include "config/logic_binding_keys.h"
#include "ui/logic_binding_runtime.h"
#include "ui/pages/logic_list/logic_list_page.h"
#include "ui/replica_restore_coordinator.h"
#include "ui/replica_window.h"
#include "platform/window_catalog.h"
#include <QHash>
#include <QScopedValueRollback>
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

void MainWindow::refreshLogicBindings(bool force, bool createMissing)
{
    if (replicaRestore_->inProgress() || refreshingLogicBindings_ || closing_ || !logicListPage_ || !windowCatalog_) { return; }
    const QScopedValueRollback guard(refreshingLogicBindings_, true);
    QList<WindowInfo> sources;
    try { sources = windowCatalog_->windows(force); } catch (const NativeException&) {}
    auto synchronized = replicaRestore_->synchronizeBindings(replicaController_.snapshot(), true, createMissing);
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
