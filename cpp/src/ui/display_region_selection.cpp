#include "ui/display_region_selection.h"

#include <QPainter>

QRectF DisplayRegionSelection::mapRect(const QRectF& view, const QRect& source) const
{
    const qreal sx = view.width() / sourceSize_.width();
    const qreal sy = view.height() / sourceSize_.height();
    return {view.left() + source.x() * sx, view.top() + source.y() * sy,
            source.width() * sx, source.height() * sy};
}

QRectF DisplayRegionSelection::activeBox(const QRectF& view) const
{
    // Offset only the painted outline so both borders remain visible when they coincide.
    return editingMonitor_ ? mapRect(view, monitor_) : mapRect(view, display_).adjusted(-3, -3, 3, 3);
}

Qt::Edges DisplayRegionSelection::edgesAt(const QRectF& view, const QPointF& point) const
{
    const QRectF box = activeBox(view);
    constexpr qreal reach = 9;
    if (!box.adjusted(-reach, -reach, reach, reach).contains(point)) { return {}; }
    const qreal left = qAbs(point.x() - box.left());
    const qreal right = qAbs(point.x() - box.right());
    const qreal top = qAbs(point.y() - box.top());
    const qreal bottom = qAbs(point.y() - box.bottom());
    const qreal dx = qMin(left, right), dy = qMin(top, bottom);
    // Keep each edge individually reachable even for a thin monitored strip.
    if (qMin(dx, dy) > reach) { return {}; }
    const auto horizontal = left < right ? Qt::LeftEdge : Qt::RightEdge;
    const auto vertical = top < bottom ? Qt::TopEdge : Qt::BottomEdge;
    if (dx <= reach && dy <= reach && box.width() > 2 * reach && box.height() > 2 * reach) {
        return horizontal | vertical;
    }
    return dx <= dy ? horizontal : vertical;
}

Qt::CursorShape DisplayRegionSelection::cursor(const QRectF& view, const QPointF& point,
                                               Qt::CursorShape fallback) const
{
    const auto edges = edgesAt(view, point);
    if (!edges) {
        return editingMonitor_ && activeBox(view).contains(point) ? Qt::SizeAllCursor : fallback;
    }
    if (edges == Qt::LeftEdge || edges == Qt::RightEdge) { return Qt::SizeHorCursor; }
    if (edges == Qt::TopEdge || edges == Qt::BottomEdge) { return Qt::SizeVerCursor; }
    return edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge)
        ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
}

bool DisplayRegionSelection::press(const QRectF& view, const QPointF& point)
{
    draggedEdges_ = edgesAt(view, point);
    pressPosition_ = point;
    moving_ = editingMonitor_ && !draggedEdges_ && activeBox(view).contains(point);
    dragStart_ = editingMonitor_ ? monitor_ : display_;
    displayStart_ = display_;
    return dragging();
}

void DisplayRegionSelection::drag(const QRectF& view, const QPointF& point)
{
    // Work in source pixels from the original press. Unmoved edges stay exact at fractional DPI.
    const auto delta = point - pressPosition_;
    const int dx = qRound(delta.x() * sourceSize_.width() / view.width());
    const int dy = qRound(delta.y() * sourceSize_.height() / view.height());
    const QRect bounds(QPoint{}, sourceSize_);
    QRect next = dragStart_;
    if (moving_) {
        next.moveLeft(qBound(0, dragStart_.x() + dx, bounds.width() - next.width()));
        next.moveTop(qBound(0, dragStart_.y() + dy, bounds.height() - next.height()));
    }
    if (draggedEdges_ & Qt::LeftEdge) {
        next.setLeft(qBound(0, dragStart_.left() + dx, editingMonitor_ ? next.right() : monitor_.left()));
    }
    if (draggedEdges_ & Qt::RightEdge) {
        next.setRight(qBound(editingMonitor_ ? next.left() : monitor_.right(),
                             dragStart_.right() + dx, bounds.right()));
    }
    if (draggedEdges_ & Qt::TopEdge) {
        next.setTop(qBound(0, dragStart_.top() + dy, editingMonitor_ ? next.bottom() : monitor_.top()));
    }
    if (draggedEdges_ & Qt::BottomEdge) {
        next.setBottom(qBound(editingMonitor_ ? next.top() : monitor_.bottom(),
                              dragStart_.bottom() + dy, bounds.bottom()));
    }
    if (editingMonitor_) {
        monitor_ = next;
        display_ = displayStart_.united(monitor_);
    } else {
        display_ = next;
    }
}

void DisplayRegionSelection::paint(QPainter& painter, const QRectF& view) const
{
    const auto outer = mapRect(view, display_).adjusted(-3, -3, 3, 3);
    const auto inner = mapRect(view, monitor_);
    const QColor blue(45, 196, 255), orange(255, 183, 67);
    painter.setPen(QPen(QColor(0, 0, 0, 190), 4));
    painter.drawRect(outer);
    painter.setPen(QPen(blue, 2));
    painter.drawRect(outer);
    painter.setPen(QPen(QColor(0, 0, 0, 190), 3));
    painter.drawRect(inner);
    painter.setPen(QPen(orange, 2, Qt::DashLine));
    painter.drawRect(inner);
    painter.setPen(QPen(Qt::black, 1));
    painter.setBrush(editingMonitor_ ? orange : blue);
    const auto box = activeBox(view);
    for (const QPointF& point : {QPointF(box.left(), box.center().y()),
                                 QPointF(box.right(), box.center().y()),
                                 QPointF(box.center().x(), box.top()),
                                 QPointF(box.center().x(), box.bottom()),
                                 box.topLeft(), box.topRight(), box.bottomLeft(), box.bottomRight()}) {
        painter.drawRect(QRectF(point - QPointF(4, 4), QSizeF(8, 8)));
    }
}
