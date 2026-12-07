#include "features/replica/replica_region_capture.h"

bool ReplicaRegionCapture::takeFrameRequest(quint64 request) noexcept
{
    if (!waitingForFrame() || frameRequest_ != request) {
        return false;
    }
    cancelFrameRequest();
    return true;
}

void ReplicaRegionCapture::startSelection(const QImage& frame)
{
    clearSelection();
    frame_ = frame;
}

void ReplicaRegionCapture::endSelection() noexcept
{
    frame_ = QImage{};
    drag_.reset();
}

void ReplicaRegionCapture::beginDrag(const QPoint& point)
{
    if (selecting()) {
        selectedRegion_.reset();
        drag_ = Drag{point, point};
    }
}

bool ReplicaRegionCapture::moveDrag(const QPoint& point)
{
    if (!drag_) {
        return false;
    }
    drag_->current = point;
    return true;
}

bool ReplicaRegionCapture::endDrag(const QPoint& point)
{
    if (!drag_) {
        return false;
    }
    selectedRegion_ = QRect(drag_->origin, point).normalized();
    drag_.reset();
    return true;
}

void ReplicaRegionCapture::clearSelection() noexcept
{
    drag_.reset();
    selectedRegion_.reset();
}

QRect ReplicaRegionCapture::selectionPreview() const noexcept
{
    if (drag_) {
        return QRect(drag_->origin, drag_->current).normalized();
    }
    return selectedRegion_.value_or(QRect{});
}
