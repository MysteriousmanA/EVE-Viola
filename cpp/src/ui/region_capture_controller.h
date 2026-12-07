#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include <QList>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QSize>

#include "features/replica/replica_manager.h"
#include "platform/window_capture_source.h"

class QWidget;
class ReplicaWindow;
class RuntimePolicy;
class ScreenRegionCaptureOverlay;

class RegionCaptureController final : public QObject {
    Q_OBJECT
public:
    struct SourceAccess {
        std::function<std::optional<std::uintptr_t>()> selectForPreset;
        std::function<QSize(std::uintptr_t)> frameSize;
        std::function<std::optional<WindowCaptureGeometry>(std::uintptr_t)> locate;
    };

    using Lookup = std::function<ReplicaWindow*(ReplicaId)>;
    using Replicas = std::function<QList<ReplicaWindow*>()>;
    using Message = std::function<void(const QString&, int)>;
    using SavePreset = std::function<void(const QRect&, int, bool)>;
    RegionCaptureController(SourceAccess sourceAccess,
        RuntimePolicy& policy, QWidget* host, Lookup lookup, Replicas replicas,
        Message message, SavePreset savePreset, std::function<void()> applyPolicy);
    ~RegionCaptureController() override;
    void replicaClosed(ReplicaId id);
    void beginScreenRegionCapture(ReplicaId id);
    void beginRegionPresetCapture();
    void cancelScreenRegionCapture();

private:
    struct CaptureSession {
        QPointer<ReplicaWindow> target;
        std::uintptr_t sourceHwnd;
        QSize sourceSize;
        WindowCaptureGeometry geometry;
        bool createPreset;
    };

    void startScreenRegionCapture(
        ReplicaWindow* target,
        std::uintptr_t sourceHwnd,
        const QSize& sourceSize,
        bool createRegionPreset);
    void finishScreenRegionCapture(const QRect& sourceRegion, bool accepted);
    [[nodiscard]] bool sourceStillValid(const CaptureSession& session) const;
    void restoreScreenRegionCaptureState();

    SourceAccess sourceAccess_;
    RuntimePolicy& policy_;
    QWidget* host_{};
    Lookup lookup_;
    Replicas replicas_;
    Message showMessage_;
    SavePreset savePreset_;
    std::function<void()> applyPolicy_;
    QPointer<ScreenRegionCaptureOverlay> screenRegionCaptureOverlay_;
    std::optional<CaptureSession> session_;
};
