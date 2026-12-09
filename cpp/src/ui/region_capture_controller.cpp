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
    std::optional<std::uintptr_t> source;
    try {
        source = sourceAccess_.selectForPreset();
    } catch (const std::runtime_error& error) {
        showMessage_(QStringLiteral("无法读取游戏窗口：%1").arg(QString::fromUtf8(error.what())), 5000);
        return;
    }
    const auto geometry = source ? sourceAccess_.locate(*source) : std::nullopt;
    if (!geometry || geometry->nativeClientBounds.isEmpty()) {
        showMessage_(QStringLiteral("没有找到可预览的 EVE 游戏窗口"), 5000);
        return;
    }
    const QSize size = geometry->nativeClientBounds.size();
    if (!preset.region.intersects(QRect(QPoint{}, size))) {
        showMessage_(QStringLiteral("监测区域完全位于游戏画面外，请调整客户端尺寸或重新框选"), 5000);
        return;
    }

    auto* dialog = new DisplayRegionPreview(frames, *source, size, preset, host_);
    preview_ = dialog;
    connect(dialog, &QDialog::finished, this, [this, dialog, preset, size, hwnd = *source](int result) {
        preview_ = nullptr;
        if (result != QDialog::Accepted) { return; }
        // The frozen image uses client pixels, so moving the game window is harmless.
        const auto current = sourceAccess_.locate(hwnd);
        if (!current || current->nativeClientBounds.size() != size) {
            showMessage_(QStringLiteral("游戏画面已变化，未保存区域修改"), 5000);
            return;
        }
        applyRegions(preset, size, dialog->monitorRegion(), dialog->displayRegion());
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

void RegionCaptureController::applyRegions(const RegionPreset& preset, QSize sourceSize,
                                           QRect monitor, const QRect& display)
{
    const QRect bounds(QPoint{}, sourceSize);
    if (monitor.isEmpty() || !bounds.contains(display) || !display.contains(monitor)) { return; }

    // Restore each untouched edge in the original coordinate space. A smaller client can
    // clip either rectangle, and editing another edge must not discard the hidden pixels.
    const auto restoreEdges = [&bounds](QRect edited, const QRect& original) {
        const QRect visible = original.intersected(bounds);
        if (edited.left() == visible.left()) { edited.setLeft(original.left()); }
        if (edited.top() == visible.top()) { edited.setTop(original.top()); }
        if (edited.right() == visible.right()) { edited.setRight(original.right()); }
        if (edited.bottom() == visible.bottom()) { edited.setBottom(original.bottom()); }
        return edited;
    };
    monitor = restoreEdges(monitor, preset.region);
    const QRect originalDisplay = expandedDisplayRegion(preset.region, preset.displayMargins, {});
    const QRect outer = restoreEdges(display, originalDisplay).united(monitor);
    emit regionsAccepted(preset, monitor, QMargins(monitor.left() - outer.left(),
        monitor.top() - outer.top(), outer.right() - monitor.right(), outer.bottom() - monitor.bottom()));
}
