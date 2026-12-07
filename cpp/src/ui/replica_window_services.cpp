#include "ui/replica_window_services.h"

#include <utility>

#include "features/replica/statistics_coordinator.h"
#include "platform/native_gateway.h"
#include "platform/window_catalog.h"

ReplicaWindowServices makeReplicaWindowServices(
    NativeGateway& gateway, StatisticsCoordinator& statistics)
{
    return {
        .sources = {
            .listSources = [&gateway] { return gateway.listEveWindows(); },
            .isPresent = [&gateway](std::uintptr_t hwnd) {
                return gateway.windowCatalog().isWindowPresent(hwnd);
            },
            .createThumbnail = [&gateway](std::uintptr_t destination, std::uintptr_t source) {
                return gateway.createThumbnail(destination, source);
            },
            .resumeThumbnailSource = [&gateway](std::uintptr_t hwnd) {
                gateway.resumeThumbnailSource(hwnd);
            },
            .activate = [&gateway](std::uintptr_t hwnd) { return gateway.activateWindowAsync(hwnd); },
        },
        .statistics = {
            .subscribe = [&statistics](ReplicaId id, QObject* owner,
                             ReplicaStatisticsSubscription::ResultHandler handler) {
                statistics.setResultHandler(id, owner, std::move(handler));
            },
            .update = [&statistics](ReplicaId id, const ReplicaSamplingRequest& request) {
                statistics.upsert(id, request.source, request.region, request.intervalMs, request.targets);
            },
            .remove = [&statistics](ReplicaId id) { statistics.remove(id); },
        },
        .frames = {
            .subscribe = [&statistics](ReplicaId id, QObject* owner,
                             ReplicaFrameCapture::FrameHandler ready, ReplicaFrameCapture::ErrorHandler failed) {
                QObject::connect(&statistics, &StatisticsCoordinator::frameReady, owner,
                    [id, ready = std::move(ready)](ReplicaId replica, quint64 request, const QImage& frame) {
                        if (replica == id) { ready(request, frame); }
                    });
                QObject::connect(&statistics, &StatisticsCoordinator::frameUnavailable, owner,
                    [id, failed = std::move(failed)](ReplicaId replica, quint64 request, const QString& error) {
                        if (replica == id) { failed(request, error); }
                    });
            },
            .request = [&statistics](ReplicaId id, std::uintptr_t hwnd) {
                return statistics.requestFrame(id, hwnd);
            },
            .cancel = [&statistics](ReplicaId id) { statistics.cancelFrame(id); },
        },
    };
}
