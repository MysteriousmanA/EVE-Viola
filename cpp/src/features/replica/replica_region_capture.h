#pragma once

#include <optional>

#include <QImage>
#include <QPoint>
#include <QRect>

class ReplicaRegionCapture final {
public:
    void setFrameRequest(quint64 request) noexcept { frameRequest_ = request; }
    [[nodiscard]] bool waitingForFrame() const noexcept { return frameRequest_ != 0; }
    [[nodiscard]] bool takeFrameRequest(quint64 request) noexcept;
    void cancelFrameRequest() noexcept { frameRequest_ = 0; }

    void startSelection(const QImage& frame);
    void endSelection() noexcept;
    [[nodiscard]] bool selecting() const noexcept { return !frame_.isNull(); }
    [[nodiscard]] const QImage& frame() const noexcept { return frame_; }

    void beginDrag(const QPoint& point);
    bool moveDrag(const QPoint& point);
    bool endDrag(const QPoint& point);
    void clearSelection() noexcept;
    [[nodiscard]] QRect selectionPreview() const noexcept;
    [[nodiscard]] const std::optional<QRect>& selectedRegion() const noexcept { return selectedRegion_; }

private:
    struct Drag {
        QPoint origin;
        QPoint current;
    };

    quint64 frameRequest_{};
    QImage frame_;
    std::optional<Drag> drag_;
    std::optional<QRect> selectedRegion_;
};
