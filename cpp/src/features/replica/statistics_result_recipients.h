#pragma once

#include <functional>
#include <optional>

#include <QHash>
#include <QObject>
#include <QPointer>

#include "features/replica/pixel_statistics_calculator.h"
#include "features/replica/replica_manager.h"

using StatisticsResultHandler = std::function<void(const std::optional<PixelStatistics>&)>;

class StatisticsResultRecipients final : public QObject {
public:
    using QObject::QObject;

    void setHandler(ReplicaId id, QObject* owner, StatisticsResultHandler handler);
    void deliver(ReplicaId id, const std::optional<PixelStatistics>& result);

private:
    struct Recipient {
        QPointer<QObject> owner;
        StatisticsResultHandler handler;
        QMetaObject::Connection ownerDestroyed;
    };

    QHash<ReplicaId, Recipient> recipients_;
};
