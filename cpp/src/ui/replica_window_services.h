#pragma once

#include <functional>
#include <optional>

#include <QFuture>
#include <QImage>

#include "features/replica/replica_manager.h"
#include "features/replica/replica_sampling_plan.h"
#include "platform/native_window_resources.h"
#include "platform/window_info.h"

class NativeGateway;
class QObject;
class StatisticsCoordinator;

struct ReplicaSourceAccess {
    std::function<QList<WindowInfo>()> listSources;
    std::function<bool(std::uintptr_t)> isPresent;
    std::function<ThumbnailHandle(std::uintptr_t, std::uintptr_t)> createThumbnail;
    std::function<void(std::uintptr_t)> resumeThumbnailSource;
    std::function<QFuture<std::optional<NativeException>>(std::uintptr_t)> activate;
};

struct ReplicaStatisticsSubscription {
    using ResultHandler = std::function<void(const std::optional<PixelStatistics>&)>;

    std::function<void(ReplicaId, QObject*, ResultHandler)> subscribe;
    std::function<void(ReplicaId, const ReplicaSamplingRequest&)> update;
    std::function<void(ReplicaId)> remove;
};

struct ReplicaFrameCapture {
    using FrameHandler = std::function<void(quint64, const QImage&)>;
    using ErrorHandler = std::function<void(quint64, const QString&)>;

    std::function<void(ReplicaId, QObject*, FrameHandler, ErrorHandler)> subscribe;
    std::function<quint64(ReplicaId, std::uintptr_t)> request;
    std::function<void(ReplicaId)> cancel;
};

struct ReplicaWindowServices {
    ReplicaSourceAccess sources;
    ReplicaStatisticsSubscription statistics;
    ReplicaFrameCapture frames;
};

[[nodiscard]] ReplicaWindowServices makeReplicaWindowServices(
    NativeGateway& gateway, StatisticsCoordinator& statistics);
