#include "ui/region_capture_controller.h"

#include <stdexcept>
#include <utility>

#include <QWidget>

#include "ui/display_region_preview.h"
#include "runtime/runtime_policy.h"
#include "ui/replica_window.h"
#include "ui/screen_region_capture_overlay.h"

RegionCaptureController::RegionCaptureController(SourceAccess sourceAccess,
    RuntimePolicy& policy, QWidget* host, Lookup lookup,
    Message message, std::function<void()> applyPolicy)
    : QObject(host)
    , sourceAccess_(std::move(sourceAccess))
    , policy_(policy)
    , host_(host)
    , lookup_(std::move(lookup))
    , showMessage_(std::move(message))
    , applyPolicy_(std::move(applyPolicy))
{
}

RegionCaptureController::~RegionCaptureController()
{
    cancelScreenRegionCapture();
}

void RegionCaptureController::replicaClosed(ReplicaId id)
{
    if (session_ && (!session_->target || session_->target->replicaId() == id)) {
        cancelScreenRegionCapture();
    }
}

void RegionCaptureController::beginScreenRegionCapture(ReplicaId id)
{
    if (session_ || preview_) {
        return;
    }
    ReplicaWindow* target = lookup_(id);
    if (target == nullptr || !target->source().has_value()) {
        showMessage_(QStringLiteral("请先为该小窗选择游戏窗口"), 4000);
        return;
    }

    const std::uintptr_t sourceHwnd = target->source()->hwnd;
    const QSize sourceSize = target->sourceFrameSize();
    const auto geometry = sourceAccess_.locate(sourceHwnd);
    if (!geometry || geometry->clientGeometry.isEmpty() || sourceSize.isEmpty()) {
        showMessage_(
            QStringLiteral("无法定位游戏画面，请确认游戏窗口仍然打开并已最大化"), 5000);
        return;
    }

    session_ = CaptureSession{target, sourceHwnd, sourceSize, *geometry};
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

void RegionCaptureController::beginDisplayPreview(const RegionPreset& preset, StatisticsCoordinator& frames)
{
    if (session_ || preview_) { return; }
    QList<WindowInfo> sources;
    try {
        sources = sourceAccess_.presetSources();
    } catch (const std::runtime_error& error) {
        showMessage_(QStringLiteral("无法读取游戏窗口：%1").arg(QString::fromUtf8(error.what())), 5000);
        return;
    }
    if (sources.isEmpty()) {
        showMessage_(QStringLiteral("没有找到可预览的 EVE 游戏窗口"), 5000);
        return;
    }

    auto* dialog = new DisplayRegionPreview(frames, sources, preset, host_);
    preview_ = dialog;
    connect(dialog, &QDialog::finished, this, [this, dialog, preset](int result) {
        preview_ = nullptr;
        if (result != QDialog::Accepted) { return; }
        const QSize current = sourceAccess_.clientSize(dialog->sourceWindow());
        if (current.isEmpty()) {
            showMessage_(QStringLiteral("无法读取所选游戏窗口的客户区尺寸，未保存区域修改。请确认窗口仍打开后重试。"), 8000);
            return;
        }
        const QSize frozen = dialog->sourceFrameSize();
        if (current != frozen) {
            showMessage_(QStringLiteral("游戏画面已变化（%1 × %2 → %3 × %4），未保存区域修改。请重新打开调整区域。")
                .arg(frozen.width()).arg(frozen.height()).arg(current.width()).arg(current.height()), 8000);
            return;
        }
        const QRect monitor = dialog->monitorRegion();
        const QRect outer = dialog->displayRegion();
        if (monitor.isEmpty() || !outer.contains(monitor)) { return; }
        emit regionsAccepted(preset, monitor, QMargins(monitor.left() - outer.left(),
            monitor.top() - outer.top(), outer.right() - monitor.right(), outer.bottom() - monitor.bottom()));
    });
    dialog->open();
}

void RegionCaptureController::cancelScreenRegionCapture()
{
    if (preview_) { preview_->reject(); }
    finishScreenRegionCapture({}, false);
}

bool RegionCaptureController::sourceStillValid(const CaptureSession& session) const
{
    const auto& target = session.target;
    if (!target || !target->source() || target->source()->hwnd != session.sourceHwnd
        || target->sourceFrameSize() != session.sourceSize) {
        return false;
    }
    const auto geometry = sourceAccess_.locate(session.sourceHwnd);
    return geometry
        && geometry->screenName == session.geometry.screenName
        && geometry->clientGeometry == session.geometry.clientGeometry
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

    if (canApply && session.target && !sourceRegion.isEmpty()) {
        session.target->setCapturedRegion(sourceRegion);
        showMessage_(QStringLiteral("截取区域已更新"), 3000);
    } else if (accepted) {
        showMessage_(QStringLiteral("游戏窗口位置或尺寸已变化，已取消本次框选"), 5000);
    }

    policy_.regionCapture = false;
    applyPolicy_();
}
