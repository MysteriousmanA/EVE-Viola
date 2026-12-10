#pragma once

#include <QObject>
#include <QTimer>

#include "config/json_config_store.h"

class ReplicaController;

class ConfigurationPersistenceCoordinator final : public QObject {
    Q_OBJECT

public:
    ConfigurationPersistenceCoordinator(QString directory, AppConfig& config,
        const ReplicaController& replicas);

    [[nodiscard]] const QString& directoryPath() const noexcept { return store_.directoryPath(); }
    [[nodiscard]] bool load(QString* error);
    void collectReplicaConfigs();
    void saveNow();
    void schedule(bool restoring);
    void cancelPending();
    void saveOnClose();
    void stop();

signals:
    void writeBlocked();
    void saveFailed(const QString& error);

private:
    JsonConfigStore store_;
    AppConfig& config_;
    const ReplicaController& replicas_;
    QTimer timer_{this};
    bool writable_{};
    bool stopped_{};
};
