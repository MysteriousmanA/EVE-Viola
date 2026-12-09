#pragma once

#include <QRectF>
#include <Qt>

class QPainter;

class DisplayRegionSelection {
public:
    DisplayRegionSelection() = default;
    DisplayRegionSelection(QSize sourceSize, QRect monitor, QRect display)
        : sourceSize_(sourceSize), monitor_(monitor), display_(display) {}

    QRect monitor() const { return monitor_; }
    QRect display() const { return display_; }
    void editMonitor(bool enabled) { release(); editingMonitor_ = enabled; }
    Qt::CursorShape cursor(const QRectF& view, const QPointF& point, Qt::CursorShape fallback) const;
    bool press(const QRectF& view, const QPointF& point);
    bool dragging() const { return moving_ || draggedEdges_ != Qt::Edges{}; }
    void drag(const QRectF& view, const QPointF& point);
    void release() { draggedEdges_ = {}; moving_ = false; }
    void paint(QPainter& painter, const QRectF& view) const;

private:
    QRectF mapRect(const QRectF& view, const QRect& source) const;
    QRectF activeBox(const QRectF& view) const;
    Qt::Edges edgesAt(const QRectF& view, const QPointF& point) const;

    QSize sourceSize_;
    QRect monitor_;
    QRect display_;
    bool editingMonitor_{};
    bool moving_{};
    QRect dragStart_;
    QRect displayStart_;
    QPointF pressPosition_;
    Qt::Edges draggedEdges_;
};
