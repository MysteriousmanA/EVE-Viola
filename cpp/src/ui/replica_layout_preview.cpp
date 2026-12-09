#include "ui/replica_layout_preview.h"

#include <limits>
#include <optional>
#include <utility>

#include <QApplication>
#include <QDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMap>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QScreen>

namespace {

constexpr int gripSize = 10;

Qt::Edges resizeEdges(const QRect& bounds, QPoint point)
{
    Qt::Edges edges;
    const int xGrip = qMin(gripSize, bounds.width() / 3);
    const int yGrip = qMin(gripSize, bounds.height() / 3);
    if (point.x() - bounds.left() < xGrip) { edges |= Qt::LeftEdge; }
    if (bounds.right() - point.x() < xGrip) { edges |= Qt::RightEdge; }
    if (point.y() - bounds.top() < yGrip) { edges |= Qt::TopEdge; }
    if (bounds.bottom() - point.y() < yGrip) { edges |= Qt::BottomEdge; }
    return edges;
}

Qt::CursorShape groupCursor(Qt::Edges edges)
{
    if (!edges) { return Qt::SizeAllCursor; }
    if (edges == Qt::LeftEdge || edges == Qt::RightEdge) { return Qt::SizeHorCursor; }
    if (edges == Qt::TopEdge || edges == Qt::BottomEdge) { return Qt::SizeVerCursor; }
    return edges == (Qt::TopEdge | Qt::LeftEdge) || edges == (Qt::BottomEdge | Qt::RightEdge)
        ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
}

QPoint controlsPosition(const QRect& area, const QSize& size, const QList<QRect>& bounds)
{
    const int dx = qMax(0, area.width() - size.width());
    const int dy = qMax(0, area.height() - size.height());
    const int mx = qMin(20, dx / 2);
    const int my = qMin(20, dy / 2);
    const QPoint preferred = area.topLeft() + QPoint(dx / 2, dy - my);
    if (const auto free = nearestFreeOrigin(size, preferred, area, bounds)) {
        return *free - area.topLeft();
    }
    qint64 bestOverlap = std::numeric_limits<qint64>::max();
    QPoint best;
    for (int y : {dy - my, my, dy / 2}) {
        for (int x : {dx / 2, mx, dx - mx}) {
            const QRect candidate(area.topLeft() + QPoint(x, y), size);
            qint64 overlap = 0;
            for (const auto& box : bounds) {
                const QRect shared = candidate.intersected(box);
                overlap += qint64(shared.width()) * shared.height();
            }
            if (overlap < bestOverlap) {
                bestOverlap = overlap;
                best = QPoint(x, y);
            }
        }
    }
    return best;
}

class LayoutPreview final : public QDialog {
public:
    LayoutPreview(QWidget* parent, QScreen* screen, QPixmap snapshot,
                  const QList<ReplicaLayoutPreviewGroup>& groups)
        : QDialog(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                  | Qt::NoDropShadowWindowHint)
        , snapshot_(std::move(snapshot))
        , origin_(screen->geometry().topLeft())
        , workArea_(screen->availableGeometry())
        , controls_(new QFrame(this))
    {
        setObjectName(QStringLiteral("replicaLayoutPreview"));
        setScreen(screen);
        setGeometry(screen->geometry());
        setMouseTracking(true);
        for (qsizetype i = 0; i < groups.size(); ++i) {
            if (QGuiApplication::screenAt(replicaGroupBounds(groups[i].windows).center()) == screen) {
                groups_.insert(i, groups[i]);
            }
        }

        auto* controls = controls_;
        controls->setObjectName(QStringLiteral("replicaLayoutControls"));
        controls->setStyleSheet(QStringLiteral(
            "QFrame#replicaLayoutControls { background: #14232e; border: 1px solid #70828d; border-radius: 8px; }"
            "QLabel { color: white; background: transparent; border: none; }"
            "QPushButton { color: white; background: #374b59; border: none; border-radius: 4px; padding: 7px 14px; }"
            "QPushButton#replicaLayoutPreviewAccept { background: #087766; }"
            "QPushButton:hover, QPushButton#replicaLayoutPreviewAccept:hover { background: #236a87; }"));
        auto* layout = new QHBoxLayout(controls);
        auto* hint = new QLabel(QStringLiteral("拖动框内可移动整组，拖动边框或四角可等比缩放\n相邻时自动贴边。此提示栏也可拖动。"), controls);
        hint->setAttribute(Qt::WA_TransparentForMouseEvents);
        controls->setCursor(Qt::OpenHandCursor);
        layout->addWidget(hint);
        auto* apply = new QPushButton(QStringLiteral("确认应用 (Enter)"), controls);
        auto* cancel = new QPushButton(QStringLiteral("取消 (Esc)"), controls);
        apply->setObjectName(QStringLiteral("replicaLayoutPreviewAccept"));
        cancel->setObjectName(QStringLiteral("replicaLayoutPreviewCancel"));
        apply->setCursor(Qt::PointingHandCursor);
        cancel->setCursor(Qt::PointingHandCursor);
        apply->setDefault(true);
        cancel->setAutoDefault(false);
        connect(apply, &QPushButton::clicked, this, &QDialog::accept);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        layout->addWidget(apply);
        layout->addWidget(cancel);
        controls->adjustSize();
        placeControls();
    }

    void collect(ReplicaLayout& result) const
    {
        for (auto it = groups_.cbegin(); it != groups_.cend(); ++it) {
            result[it.key()] = it->windows;
        }
    }

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) { return; }
        const QPoint local = event->position().toPoint();
        if (controls_->geometry().contains(local)) {
            controlsOffset_ = local - controls_->pos();
            controls_->setCursor(Qt::ClosedHandCursor);
            return;
        }
        const QPoint point = local + origin_;
        const auto index = groupAt(point);
        if (index < 0) { return; }
        const auto& initial = groups_[index].windows;
        const auto edges = resizeEdges(replicaGroupBounds(initial), point);
        drag_ = Drag{index, point, edges, initial, boundsExcept(index)};
        setCursor(groupCursor(edges));
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        const QPoint local = event->position().toPoint();
        if (controlsOffset_ || drag_) {
            updateDrag(local);
        } else {
            updateCursor(local + origin_);
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton) { return; }
        const QPoint local = event->position().toPoint();
        updateDrag(local);
        drag_.reset();
        controlsOffset_.reset();
        controls_->setCursor(Qt::OpenHandCursor);
        updateCursor(local + origin_);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        if (snapshot_.isNull()) {
            painter.fillRect(rect(), QColor(40, 52, 62));
        } else {
            // Map the entire native-resolution capture to this screen's logical extent.
            painter.drawPixmap(rect(), snapshot_);
        }
        painter.fillRect(rect(), QColor(4, 12, 20, 112));
        QFont font = painter.font();
        font.setBold(true);
        painter.setFont(font);
        const QFontMetrics metrics(font);
        painter.translate(-origin_);
        for (const auto& group : std::as_const(groups_)) {
            const QRect bounds = replicaGroupBounds(group.windows);
            QColor tint = group.color;
            tint.setAlpha(28);
            painter.fillRect(bounds, tint);
            tint.setAlpha(38);
            for (qsizetype i = 0; i < group.windows.size(); ++i) {
                const QRect window = group.windows[i];
                painter.fillRect(window.adjusted(1, 1, -1, -1), tint);
                painter.setPen(QPen(group.color, 1));
                painter.drawRect(window.adjusted(1, 1, -2, -2));
                const QRect inside = window.adjusted(4, 4, -4, -4);
                const QString text = metrics.elidedText(
                    group.labels.value(i), Qt::ElideRight, qMax(0, inside.width() - 12));
                if (text.isEmpty() || inside.height() < metrics.height()) { continue; }
                const QSize size(metrics.horizontalAdvance(text) + 12, metrics.height() + 6);
                QRect badge(QPoint(), size.boundedTo(inside.size()));
                badge.moveCenter(inside.center());
                painter.fillRect(badge, QColor(10, 20, 28, 235));
                painter.setPen(Qt::white);
                painter.drawText(badge, Qt::AlignCenter, text);
            }
            painter.setPen(QPen(group.color, 4));
            painter.drawRect(QRectF(bounds).adjusted(2, 2, -2, -2));
            const int side = qMin(gripSize, qMin(bounds.width(), bounds.height()) / 3);
            for (int x : {bounds.left(), bounds.right() - side + 1}) {
                for (int y : {bounds.top(), bounds.bottom() - side + 1}) {
                    const QRect grip(x, y, side, side);
                    painter.fillRect(grip, group.color);
                    if (side > 4) { painter.fillRect(grip.adjusted(2, 2, -2, -2), Qt::white); }
                }
            }
        }
    }

private:
    struct Drag {
        qsizetype index;
        QPoint start;
        Qt::Edges edges;
        QList<QRect> initial;
        QList<QRect> obstacles;
    };

    qsizetype groupAt(QPoint point) const
    {
        for (auto it = groups_.cbegin(); it != groups_.cend(); ++it) {
            if (replicaGroupBounds(it->windows).contains(point)) { return it.key(); }
        }
        return -1;
    }

    QList<QRect> boundsExcept(qsizetype index) const
    {
        QList<QRect> result;
        for (auto it = groups_.cbegin(); it != groups_.cend(); ++it) {
            if (it.key() != index) { result.append(replicaGroupBounds(it->windows)); }
        }
        return result;
    }

    void placeControls()
    {
        controls_->move(controlsPosition(rect().translated(origin_), controls_->size(), boundsExcept(-1)));
    }

    void updateCursor(QPoint point)
    {
        const auto it = groups_.constFind(groupAt(point));
        setCursor(it == groups_.cend() ? Qt::ArrowCursor
            : groupCursor(resizeEdges(replicaGroupBounds(it->windows), point)));
    }

    void updateDrag(QPoint local)
    {
        if (controlsOffset_) {
            const QPoint pos = local - *controlsOffset_;
            controls_->move(qBound(0, pos.x(), qMax(0, width() - controls_->width())),
                            qBound(0, pos.y(), qMax(0, height() - controls_->height())));
            return;
        }
        if (!drag_) { return; }
        auto& group = groups_[drag_->index];
        const QPoint delta = local + origin_ - drag_->start;
        auto next = drag_->initial;
        if (!delta.isNull()) {
            next = drag_->edges
                ? resizeReplicaGroup(drag_->initial, group.constraints, drag_->edges, delta, workArea_, drag_->obstacles)
                : moveReplicaGroup(drag_->initial, delta, workArea_, drag_->obstacles);
        }
        if (next == group.windows) { return; }
        const QRect previous = replicaGroupBounds(group.windows);
        group.windows = std::move(next);
        const QRect current = replicaGroupBounds(group.windows);
        if (controls_->geometry().intersects(current.translated(-origin_))) { placeControls(); }
        update(previous.united(current).translated(-origin_));
    }

    QPixmap snapshot_;
    QPoint origin_;
    QRect workArea_;
    QFrame* controls_;
    QMap<qsizetype, ReplicaLayoutPreviewGroup> groups_;
    std::optional<Drag> drag_;
    std::optional<QPoint> controlsOffset_;
};

} // namespace

bool showReplicaLayoutPreview(
    QWidget* owner,
    const QList<ReplicaLayoutPreviewGroup>& groups,
    std::function<void(const ReplicaLayout&)> accept)
{
    auto screens = QGuiApplication::screens();
    if (!owner || !accept || groups.isEmpty() || screens.isEmpty()) {
        return false;
    }
    for (const auto& group : groups) {
        if (group.windows.isEmpty() || !QGuiApplication::screenAt(replicaGroupBounds(group.windows).center())) {
            return false;
        }
    }
    const auto ownerIndex = screens.indexOf(owner->screen());
    if (ownerIndex > 0) {
        screens.swapItemsAt(0, ownerIndex);
    }

    // Finish every capture before showing any window, including on mixed-DPI desktops.
    QList<QPixmap> snapshots;
    for (auto* screen : screens) {
        const QPixmap snapshot = screen->grabWindow(0);
        if (snapshot.isNull() && QGuiApplication::platformName() != QStringLiteral("offscreen")) {
            return false;
        }
        snapshots.append(snapshot);
    }

    auto* primary = new LayoutPreview(owner, screens.first(), snapshots.first(), groups);
    QList<LayoutPreview*> windows{primary};
    for (qsizetype i = 1; i < screens.size(); ++i) {
        auto* window = new LayoutPreview(primary, screens.at(i), snapshots.at(i), groups);
        QObject::connect(window, &QDialog::finished, primary, &QDialog::done);
        windows.append(window);
    }
    QObject::connect(primary, &QDialog::finished, primary,
        [windows, count = groups.size(), owner = QPointer<QWidget>(owner), accept = std::move(accept)](int result) {
            for (auto* window : windows) {
                window->hide();
            }
            windows.first()->deleteLater();
            if (result == QDialog::Accepted && owner) {
                ReplicaLayout layout(count);
                for (auto* window : windows) { window->collect(layout); }
                accept(layout);
            }
        }, Qt::SingleShotConnection);
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, primary, &QDialog::reject);
    QObject::connect(qApp, &QGuiApplication::screenRemoved, primary, &QDialog::reject);
    QObject::connect(qApp, &QGuiApplication::screenAdded, primary, &QDialog::reject);
    for (auto* screen : screens) {
        QObject::connect(screen, &QScreen::geometryChanged, primary, &QDialog::reject);
        QObject::connect(screen, &QScreen::availableGeometryChanged, primary, &QDialog::reject);
    }
    for (auto* window : windows) {
        window->showFullScreen();
        window->raise();
    }
    primary->activateWindow();
    return true;
}
