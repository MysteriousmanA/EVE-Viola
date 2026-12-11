#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"
#include "ui/replica_restore_coordinator.h"
#include "app/activation_coordinator.h"

#include <QMessageBox>
#include <QStatusBar>
#include <QTimer>
#include "ui/pages/replica_list/replica_list_page.h"
#include "ui/pages/quick_switch/quick_switch_controller.h"
#include "ui/page_partition_page.h"
#include "ui/replica_window.h"

void MainWindow::connectPersistenceWarnings()
{
    connect(&persistence_, &ConfigurationPersistenceCoordinator::writeBlocked, this, [this] {
        statusBar()->showMessage(QStringLiteral("配置加载失败，自动保存已暂停；修复配置后请重新启动。"));
    });
    connect(&persistence_, &ConfigurationPersistenceCoordinator::saveFailed, this,
        [this](const QString& error) {
            QMessageBox::warning(this, QStringLiteral("配置未保存"), error);
        });
}

void MainWindow::showConfigurationLoadWarning(const QString& loadError)
{
    QTimer::singleShot(0, this, [this, loadError] {
        QMessageBox::warning(
            this,
            QStringLiteral("配置未加载"),
            loadError + QStringLiteral("\n原文件未被覆盖。"));
    });
}

void MainWindow::refreshConfigurationPages()
{
    activation_->setAutomaticActivationMouseQuietPeriodMs(
        config_.automaticActivationMouseQuietPeriodMs);
    refreshRegionPresets();
    colorLogic_->refreshRules();
    quickSwitchController_->refresh();
    pagePartitionPage_->setPartitionConfig(config_.pagePartition);
    for (auto* window : registry().windows()) {
        window->setAutomaticActivationEnabled(
            runtimePolicy_.automaticActivation(config_.activateSourceOnColorLogicTrigger));
        window->setAutomaticActivationCooldownMs(
            config_.automaticActivationCooldownMs);
    }
    refreshHomePage();
    refreshReplicaFilters();
    refreshReplicaGroups();
}

void MainWindow::persistConfiguration()
{
    persistence_.saveNow();
}

ReplicaConfig MainWindow::replicaConfigFor(ReplicaId id, ReplicaConfig config) const
{
    return replicaController_.contains(id) ? replicaController_.desiredConfig(id) : config;
}

void MainWindow::schedulePersistReplicas()
{
    persistence_.schedule(replicaRestore_->inProgress());
}
