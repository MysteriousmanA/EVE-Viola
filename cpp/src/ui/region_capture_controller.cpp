#include "ui/region_capture_controller.h"

#include <stdexcept>
#include <utility>

#include <QWidget>

#include "config/app_config.h"
#include "runtime/runtime_policy.h"
#include "ui/replica_window.h"
#include "ui/screen_region_capture_overlay.h"

RegionCaptureController::RegionCaptureController(SourceAccess sourceAccess,
    RuntimePolicy& policy, QWidget* host, Lookup lookup, Replicas replicas,
    Message message, SavePreset savePreset, std::function<void()> applyPolicy)
    : QObject(host)
    , sourceAccess_(std::move(sourceAccess))
    , policy_(policy)
    , host_(host)
    , lookup_(std::move(lookup))
    , replicas_(std::move(replicas))
    , showMessage_(std::move(message))
    , savePreset_(std::move(savePreset))
    , applyPolicy_(std::move(applyPolicy))
{
}

RegionCaptureController::~RegionCaptureController()
{
    cancelScreenRegionCapture();
}

void RegionCaptureController::replicaClosed(ReplicaId id)
{
    if (session_ && !session_->createPreset
        && (!session_->target || session_->target->replicaId() == id)) {
        cancelScreenRegionCapture();
    }
}

void RegionCaptureController::beginScreenRegionCapture(ReplicaId id)
{
    if (session_) {
        return;
    }
    ReplicaWindow* target = lookup_(id);
    if (target == nullptr || !target->source().has_value()) {
        showMessage_(QStringLiteral("请先为该小窗选择游戏窗口"), 4000);
        return;
    }

    const std::uintptr_t sourceHwnd = target->source()->hwnd;
    const QSize sourceSize = target->sourceFrameSize();
    startScreenRegionCapture(target, sourceHwnd, sourceSize, false);
}

void RegionCaptureController::beginRegionPresetCapture()
{
    if (session_) {
        return;
    }

    try {
        const auto sourceHwnd = sourceAccess_.selectForPreset();
        if (!sourceHwnd) {
            showMessage_(QStringLiteral("没有找到可框选的 EVE 游戏窗口"), 5000);
            return;
        }

        QSize sourceSize;
        for (ReplicaWindow* window : replicas_()) {
            if (window != nullptr && window->source().has_value()
                && window->source()->hwnd == *sourceHwnd) {
                sourceSize = window->sourceFrameSize();
                break;
            }
        }
        if (sourceSize.isEmpty()) {
            sourceSize = sourceAccess_.frameSize(*sourceHwnd);
        }
        startScreenRegionCapture(nullptr, *sourceHwnd, sourceSize, true);
    } catch (const std::runtime_error& error) {
        showMessage_(
            QStringLiteral("无法读取游戏画面尺寸：%1")
                .arg(QString::fromUtf8(error.what())),
            5000);
    }
}

void RegionCaptureController::cancelScreenRegionCapture()
{
    finishScreenRegionCapture({}, false);
}

void RegionCaptureController::startScreenRegionCapture(
    ReplicaWindow* target,
    std::uintptr_t sourceHwnd,
    const QSize& sourceSize,
    bool createRegionPreset)
{
    if (session_) {
        return;
    }
    const auto geometry = sourceAccess_.locate(sourceHwnd);
    if (!geometry || sourceSize.isEmpty()) {
        showMessage_(
            QStringLiteral("无法定位游戏画面，请确认游戏窗口仍然打开并已最大化"), 5000);
        return;
    }

    session_ = CaptureSession{target, sourceHwnd, sourceSize, *geometry, createRegionPreset};
    policy_.regionCapture = true;
    applyPolicy_();

    auto* overlay = new ScreenRegionCaptureOverlay(
        geometry->screenGeometry,
        geometry->clientGeometry,
        sourceSize,
        host_);
    screenRegionCaptureOverlay_ = overlay;
    connect(overlay, &ScreenRegionCaptureOverlay::selectionFinished,
        this, &RegionCaptureController::finishScreenRegionCapture);
    connect(overlay, &QObject::destroyed,
        this, &RegionCaptureController::cancelScreenRegionCapture);
    overlay->show();
    overlay->raise();
    overlay->activateWindow();
    overlay->setFocus(Qt::OtherFocusReason);
}

bool RegionCaptureController::sourceStillValid(const CaptureSession& session) const
{
    if (session.createPreset) {
        // Presets use the region measured at capture start as long as the source remains locatable.
        return sourceAccess_.locate(session.sourceHwnd).has_value();
    }

    const auto& target = session.target;
    if (!target || !target->source() || target->source()->hwnd != session.sourceHwnd
        || target->sourceFrameSize() != session.sourceSize) {
        return false;
    }
    const auto geometry = sourceAccess_.locate(session.sourceHwnd);
    return geometry
        && geometry->screenName == session.geometry.screenName
        && geometry->nativeClientBounds == session.geometry.nativeClientBounds;
}

void RegionCaptureController::finishScreenRegionCapture(const QRect& sourceRegion, bool accepted)
{
    if (!session_) {
        return;
    }

    const CaptureSession session = *session_;
    const bool canApply = accepted && sourceStillValid(session);
    session_.reset();
    const auto overlay = std::exchange(screenRegionCaptureOverlay_, {});
    if (overlay) {
        // A closed overlay can be deleted after a new capture has started.
        disconnect(overlay, nullptr, this, nullptr);
        if (overlay->isVisible()) {
            overlay->close();
        }
    }

    if (canApply && !sourceRegion.isEmpty() && session.createPreset) {
        restoreScreenRegionCaptureState();
        savePreset_(sourceRegion, kDefaultStatisticsIntervalMs, true);
        return;
    }
    if (canApply && session.target && !sourceRegion.isEmpty()) {
        session.target->setCapturedRegion(sourceRegion);
        showMessage_(QStringLiteral("截取区域已更新"), 3000);
    } else if (accepted && session.createPreset) {
        showMessage_(QStringLiteral("游戏窗口已关闭，未保存区域预设"), 5000);
    } else if (accepted) {
        showMessage_(QStringLiteral("游戏窗口位置或尺寸已变化，已取消本次框选"), 5000);
    }

    restoreScreenRegionCaptureState();
}

void RegionCaptureController::restoreScreenRegionCaptureState()
{
    policy_.regionCapture = false;
    applyPolicy_();
}
