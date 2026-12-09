#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include <QObject>
#include <QPointer>
#include <QRect>
#include <QSize>

#include "config/config_types.h"
#include "features/replica/replica_manager.h"
#include "platform/window_capture_source.h"

class QWidget;
class ReplicaWindow;
class RuntimePolicy;
class ScreenRegionCaptureOverlay;
class DisplayRegionPreview;
class StatisticsCoordinator;

class RegionCaptureController final : public QObject {
    Q_OBJECT
public:
    struct SourceAccess {
        std::function<std::optional<std::uintptr_t>()> selectForPreset;
        std::function<std::optional<WindowCaptureGeometry>(std::uintptr_t)> locate;
    };

    using Lookup = std::function<ReplicaWindow*(ReplicaId)>;
    using Message = std::function<void(const QString&, int)>;
    RegionCaptureController(SourceAccess sourceAccess,
        RuntimePolicy& policy, QWidget* host, Lookup lookup,
        Message message, std::function<void()> applyPolicy);
    ~RegionCaptureController() override;
    void replicaClosed(ReplicaId id);
    void beginScreenRegionCapture(ReplicaId id);
    void beginDisplayPreview(const RegionPreset& preset, StatisticsCoordinator& frames);
    void cancelScreenRegionCapture();

signals:
    void regionsAccepted(const RegionPreset& original, const QRect& monitor, const QMargins& margins);

private:
    struct CaptureSession {
        QPointer<ReplicaWindow> target;
        std::uintptr_t sourceHwnd;
        QSize sourceSize;
        WindowCaptureGeometry geometry;
    };

    void applyRegions(const RegionPreset& preset, QSize sourceSize, QRect monitor, const QRect& display);
    void finishScreenRegionCapture(const QRect& sourceRegion, bool accepted);
    [[nodiscard]] bool sourceStillValid(const CaptureSession& session) const;

    SourceAccess sourceAccess_;
    RuntimePolicy& policy_;
    QWidget* host_{};
    Lookup lookup_;
    Message showMessage_;
    std::function<void()> applyPolicy_;
    QPointer<DisplayRegionPreview> preview_;
    QPointer<ScreenRegionCaptureOverlay> screenRegionCaptureOverlay_;
    std::optional<CaptureSession> session_;
};
