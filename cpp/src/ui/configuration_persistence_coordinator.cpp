#include "ui/configuration_persistence_coordinator.h"

#include <utility>

#include "config/config_types.h"
#include "config/startup_config.h"
#include "features/replica/replica_controller.h"

ConfigurationPersistenceCoordinator::ConfigurationPersistenceCoordinator(
    QString directory, AppConfig& config, const ReplicaController& replicas)
    : store_(std::move(directory))
    , config_(config)
    , replicas_(replicas)
{
    timer_.setSingleShot(true);
    timer_.setInterval(500);
    connect(&timer_, &QTimer::timeout, this, &ConfigurationPersistenceCoordinator::saveNow);
}

bool ConfigurationPersistenceCoordinator::load(QString* error)
{
    writable_ = store_.load(config_, error);
    if (writable_) { prepareStartupConfig(config_); }
    return writable_;
}

void ConfigurationPersistenceCoordinator::collectReplicaConfigs()
{
    config_.replicas = replicas_.snapshot();
}

void ConfigurationPersistenceCoordinator::saveNow()
{
    if (!writable_) {
        emit writeBlocked();
        return;
    }
    collectReplicaConfigs();
    QString error;
    if (!store_.save(config_, &error)) { emit saveFailed(error); }
}

void ConfigurationPersistenceCoordinator::schedule(bool restoring)
{
    if (!stopped_ && !restoring) { timer_.start(); }
}

void ConfigurationPersistenceCoordinator::cancelPending()
{
    timer_.stop();
}

void ConfigurationPersistenceCoordinator::stop()
{
    stopped_ = true;
    cancelPending();
}

void ConfigurationPersistenceCoordinator::saveOnClose()
{
    if (stopped_) { return; }
    // Stop delayed writes before a save warning can enter a nested event loop.
    stop();
    saveNow();
}
