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
    connect(&services_.persistence, &ConfigurationPersistenceCoordinator::writeBlocked, this, [this] {
        statusBar()->showMessage(QStringLiteral("配置加载失败，自动保存已暂停；修复配置后请重新启动。"));
    });
    connect(&services_.persistence, &ConfigurationPersistenceCoordinator::saveFailed, this,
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
    services_.activation.setAutomaticActivationMouseQuietPeriodMs(
        services_.config.automaticActivationMouseQuietPeriodMs);
    refreshRegionPresets();
    services_.colorLogic.refreshRules();
    quickSwitchController_->refresh();
    pagePartitionPage_->setPartitionConfig(services_.config.pagePartition);
    for (auto* window : registry().windows()) {
        window->setAutomaticActivationEnabled(
            services_.policy.automaticActivation(services_.config.activateSourceOnColorLogicTrigger));
        window->setAutomaticActivationCooldownMs(
            services_.config.automaticActivationCooldownMs);
    }
    refreshHomePage();
    refreshReplicaFilters();
    refreshReplicaGroups();
}

void MainWindow::persistConfiguration()
{
    services_.persistence.saveNow();
}

ReplicaConfig MainWindow::replicaConfigFor(ReplicaId id, ReplicaConfig config) const
{
    return services_.replicas.contains(id) ? services_.replicas.desiredConfig(id) : config;
}

void MainWindow::schedulePersistReplicas()
{
    services_.persistence.schedule(services_.restore.inProgress());
}
