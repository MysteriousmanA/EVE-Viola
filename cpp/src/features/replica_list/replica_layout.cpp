#include "features/replica_list/replica_layout.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <utility>
#include <QMap>
#include <QRegion>
#include <QSet>

QRect replicaGroupBounds(const QList<QRect>& group)
{
    QRect bounds;
    for (const auto& rect : group) { bounds |= rect; }
    return bounds;
}

namespace {
enum class Placement { KeepSingles, LargerFirst, Compact };
constexpr int snapDistance = 6;

QList<int> indices(qsizetype count)
{
    QList<int> result(count);
    std::iota(result.begin(), result.end(), 0);
    return result;
}

// Compare against the start of the band so a staircase of small offsets
// cannot gradually merge two distinct rows or columns.
QList<int> bands(const QList<QRect>& windows, Qt::Orientation axis)
{
    const auto start = [&](int i) {
        return axis == Qt::Horizontal ? windows[i].left() : windows[i].top();
    };
    const auto extent = [&](int i) {
        return axis == Qt::Horizontal ? windows[i].width() : windows[i].height();
    };
    auto order = indices(windows.size());
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return start(a) < start(b); });
    QList<int> result(windows.size());
    int first = order.first();
    int band = 0;
    for (int i : order) {
        if (2 * (start(i) - start(first)) >= std::min(extent(i), extent(first))) {
            first = i;
            ++band;
        }
        result[i] = band;
    }
    return result;
}

// Cell coordinates may be inferred band numbers or the previous grid's exact
// edges. Rebuild offsets from integer sizes so rounding cannot open seams.
QList<QRect> grid(QList<QRect> windows, const QList<QPoint>& cells)
{
    QMap<int, int> widths;
    QMap<int, int> heights;
    for (qsizetype i = 0; i < windows.size(); ++i) {
        auto& width = widths[cells[i].x()];
        auto& height = heights[cells[i].y()];
        width = std::max(width, windows[i].width());
        height = std::max(height, windows[i].height());
    }
    for (auto* sizes : {&widths, &heights}) {
        int offset = 0;
        for (int& size : *sizes) {
            const int next = offset + size;
            size = offset;
            offset = next;
        }
    }
    for (qsizetype i = 0; i < windows.size(); ++i) {
        windows[i].moveTo(widths.value(cells[i].x()), heights.value(cells[i].y()));
    }
    return windows;
}

QList<QRect> scaledWindows(QList<QRect> windows, const QList<ReplicaSizeConstraint>& constraints,
                           double scale)
{
    for (qsizetype i = 0; i < windows.size(); ++i) {
        const auto& limit = constraints[i];
        const int width = std::max(limit.minimum.width(), qRound(windows[i].width() * scale));
        // ReplicaWindow enforces the source aspect ratio after rounding the width.
        const int height = limit.aspectRatio > 0 ? qRound(width / limit.aspectRatio)
                                                : qRound(windows[i].height() * scale);
        windows[i].setSize(QSize(width, std::max(limit.minimum.height(), height)));
    }
    return windows;
}

} // namespace

// Each obstacle excludes the origins where the group would overlap it by at
// least one pixel. The adjacent row and column of origins remain selectable.
std::optional<QPoint> nearestFreeOrigin(QSize size, QPointF preferred, const QRect& area,
                                       const QList<QRect>& occupied)
{
    const QSize range = area.size() - size + QSize(1, 1);
    if (range.isEmpty()) { return std::nullopt; }
    QRegion origins(QRect(area.topLeft(), range));
    for (const auto& other : occupied) {
        origins -= other.adjusted(1 - size.width(), 1 - size.height(), 0, 0);
    }
    if (origins.isEmpty()) { return std::nullopt; }
    QPoint best;
    double distance = std::numeric_limits<double>::max();
    for (const QRect& allowed : origins) {
        const QPoint candidate(std::clamp(qRound(preferred.x()), allowed.left(), allowed.right()),
                               std::clamp(qRound(preferred.y()), allowed.top(), allowed.bottom()));
        const QPointF delta = candidate - preferred;
        const double cost = QPointF::dotProduct(delta, delta);
        if (cost < distance) {
            best = candidate;
            distance = cost;
        }
    }
    return best;
}

namespace {
std::optional<QList<QRect>> arrangeGroup(const QList<QRect>& windows, const QList<QRect>& sized,
                                        const QRect& area, const QList<QRect>& occupied,
                                        Placement placement, bool allowWrapping)
{
    const bool packFromCorner = placement == Placement::Compact;
    const auto columns = bands(windows, Qt::Horizontal);
    const auto rows = bands(windows, Qt::Vertical);
    QList<QPoint> cells;
    QSet<QPoint> used;
    for (qsizetype i = 0; i < windows.size(); ++i) {
        cells.append(QPoint(columns[i], rows[i]));
        used.insert(cells.last());
    }
    const auto tryGrid = [&]() -> std::optional<QList<QRect>> {
        auto result = grid(sized, cells);
        QPointF preferred;
        for (qsizetype i = 0; i < windows.size(); ++i) {
            preferred += QRectF(windows[i]).center() - QRectF(result[i]).center();
        }
        preferred /= windows.size();
        if (packFromCorner) { preferred = area.topLeft(); }
        const auto origin = nearestFreeOrigin(replicaGroupBounds(result).size(), preferred, area, occupied);
        if (!origin) { return std::nullopt; }
        for (auto& rect : result) { rect.translate(*origin); }
        return result;
    };
    if (used.size() == windows.size()) {
        if (auto result = tryGrid()) { return result; }
        if (!allowWrapping) { return std::nullopt; }
    }

    // Stacked windows share a cell. Also try nearby column counts when
    // the inferred grid is too wide or tall for the remaining space.
    auto order = indices(windows.size());
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        if (rows[a] != rows[b]) { return rows[a] < rows[b]; }
        if (windows[a].x() != windows[b].x()) { return windows[a].x() < windows[b].x(); }
        return windows[a].y() < windows[b].y();
    });
    int preferredColumns = *std::max_element(columns.begin(), columns.end()) + 1;
    if (used.size() == 1 && windows.size() > 1) {
        QRect span;
        for (const auto& window : windows) { span |= QRect(window.topLeft(), QSize(1, 1)); }
        if (span.height() > span.width()) {
            std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
                return windows[a].y() < windows[b].y();
            });
        } else {
            preferredColumns = span.width() == 1
                ? static_cast<int>(std::ceil(std::sqrt(windows.size())))
                : static_cast<int>(windows.size());
        }
    }
    auto counts = indices(windows.size());
    for (int& count : counts) { ++count; }
    std::stable_sort(counts.begin(), counts.end(), [&](int a, int b) {
        return std::abs(a - preferredColumns) < std::abs(b - preferredColumns);
    });
    for (int count : counts) {
        for (int i = 0; i < order.size(); ++i) {
            cells[order[i]] = QPoint(i % count, i / count);
        }
        if (auto result = tryGrid()) { return result; }
    }
    return std::nullopt;
}

std::optional<ReplicaLayout> arrange(const ReplicaLayout& groups, const ReplicaLayout& sized,
                                     const QRect& workArea, bool allowWrapping)
{
    auto order = indices(groups.size());
    for (auto placement : {Placement::KeepSingles, Placement::LargerFirst, Placement::Compact}) {
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            return placement == Placement::KeepSingles ? groups[a].size() < groups[b].size()
                                                      : groups[a].size() > groups[b].size();
        });
        ReplicaLayout result(groups.size());
        QList<QRect> occupied;
        bool fits = true;
        for (int i : order) {
            if (groups[i].isEmpty()) { continue; }
            auto placed = arrangeGroup(groups[i], sized[i], workArea, occupied, placement, allowWrapping);
            if (!placed) {
                fits = false;
                break;
            }
            result[i] = *placed;
            occupied.append(replicaGroupBounds(*placed));
        }
        if (fits) { return result; }
    }
    return std::nullopt;
}

int snapCoordinate(int requested, const QList<int>& edges)
{
    int best = requested;
    int distance = snapDistance + 1;
    for (int edge : edges) {
        const int difference = std::abs(requested - edge);
        if (difference < distance) {
            best = edge;
            distance = difference;
        }
    }
    return best;
}

int anchoredOffset(int difference, bool leading, bool trailing)
{
    if (leading) { return difference; }
    return trailing ? 0 : difference / 2;
}

// Both the initial fit and a drag past a boundary need the largest valid
// integer-pixel layout between a known fit and an oversized request.
template<typename Layout, typename TryScale>
Layout largestFit(double low, double high, Layout best, TryScale tryScale)
{
    for (int step = 0; step < 24; ++step) {
        const double scale = std::midpoint(low, high);
        if (auto candidate = tryScale(scale)) {
            low = scale;
            best = std::move(*candidate);
        } else {
            high = scale;
        }
    }
    return best;
}
} // namespace

std::optional<ReplicaLayout> optimizeReplicaLayout(
    const ReplicaLayout& groups, const QRect& workArea,
    const QList<QList<ReplicaSizeConstraint>>& constraints)
{
    if (!constraints.isEmpty() && constraints.size() != groups.size()) { return std::nullopt; }
    for (qsizetype i = 0; i < constraints.size(); ++i) {
        if (constraints[i].size() != groups[i].size()) { return std::nullopt; }
    }

    // Preserve the inferred rows and columns whenever they fit, even if the
    // preview needs a smaller initial scale. Wrap only as a last resort.
    for (bool allowWrapping : {false, true}) {
        if (auto layout = arrange(groups, groups, workArea, allowWrapping)) { return layout; }
        if (constraints.isEmpty()) { continue; }
        const auto fit = [&](double scale) {
            ReplicaLayout sized;
            for (qsizetype i = 0; i < groups.size(); ++i) {
                sized.append(scaledWindows(groups[i], constraints[i], scale));
            }
            return arrange(groups, sized, workArea, allowWrapping);
        };
        if (auto minimum = fit(0)) {
            return largestFit(0, 1, std::move(*minimum), fit);
        }
    }
    return std::nullopt;
}

QList<QRect> moveReplicaGroup(const QList<QRect>& group, QPoint delta, const QRect& area,
                              const QList<QRect>& obstacles)
{
    if (group.isEmpty() || delta.isNull()) { return group; }
    const QRect bounds = replicaGroupBounds(group);
    const QRect requested = bounds.translated(delta);
    QList<int> xs{area.left(), area.right() + 1 - bounds.width()};
    QList<int> ys{area.top(), area.bottom() + 1 - bounds.height()};
    const int reach = snapDistance + 1;
    const QRect nearby = requested.adjusted(-reach, -reach, reach, reach);
    for (const auto& other : obstacles) {
        if (!nearby.intersects(other)) { continue; }
        xs << other.left() - bounds.width() << other.right() + 1
           << other.left() << other.right() + 1 - bounds.width();
        ys << other.top() - bounds.height() << other.bottom() + 1
           << other.top() << other.bottom() + 1 - bounds.height();
    }
    const QPoint snapped(snapCoordinate(requested.x(), xs), snapCoordinate(requested.y(), ys));
    const auto origin = nearestFreeOrigin(bounds.size(), snapped, area, obstacles);
    if (!origin) { return group; }
    auto result = group;
    for (auto& rect : result) { rect.translate(*origin - bounds.topLeft()); }
    return result;
}

QList<QRect> resizeReplicaGroup(const QList<QRect>& group, const QList<ReplicaSizeConstraint>& constraints,
                                Qt::Edges edges, QPoint delta, const QRect& area, const QList<QRect>& obstacles)
{
    if (group.isEmpty() || group.size() != constraints.size() || delta.isNull()) { return group; }
    const QRect bounds = replicaGroupBounds(group);
    const bool left = edges.testFlag(Qt::LeftEdge);
    const bool right = edges.testFlag(Qt::RightEdge);
    const bool top = edges.testFlag(Qt::TopEdge);
    const bool bottom = edges.testFlag(Qt::BottomEdge);
    // Project the pointer movement onto the dragged edge or diagonal.
    const QPointF direction((int(right) - int(left)) * bounds.width(),
                            (int(bottom) - int(top)) * bounds.height());
    if (direction.isNull()) { return group; }
    double minimumScale = 0;
    QList<QPoint> cells;
    for (qsizetype i = 0; i < group.size(); ++i) {
        cells.append(group[i].topLeft());
        minimumScale = std::max({minimumScale,
            double(constraints[i].minimum.width()) / group[i].width(),
            double(constraints[i].minimum.height()) / group[i].height()});
    }
    const double requested = std::max(minimumScale,
        1.0 + QPointF::dotProduct(delta, direction) / QPointF::dotProduct(direction, direction));
    const auto resized = [&](double scale) -> std::optional<QList<QRect>> {
        auto result = grid(scaledWindows(group, constraints, scale), cells);
        QRect target = replicaGroupBounds(result);
        const QSize difference = bounds.size() - target.size();
        target.moveTo(bounds.left() + anchoredOffset(difference.width(), left, right),
                      bounds.top() + anchoredOffset(difference.height(), top, bottom));
        if (!area.contains(target)) { return std::nullopt; }
        for (const auto& other : obstacles) {
            if (target.intersects(other)) { return std::nullopt; }
        }
        for (auto& rect : result) { rect.translate(target.topLeft()); }
        return result;
    };
    if (auto result = resized(requested)) { return *result; }

    return largestFit(1, requested, group, resized);
}
