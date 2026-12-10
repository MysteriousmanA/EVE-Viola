#include "ui/desktop_pet/floating_pet_window.h"

#include <QPainter>
#include <QPen>
#include "ui/desktop_pet/avatar_painting.h"

using namespace DesktopPetUi;

FloatingPetWindow::FloatingPetWindow()
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint
                           | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint)
{
    setObjectName(QStringLiteral("desktopPetFloatingWindow"));
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setMouseTracking(true);
    initializeMessageBubble();
    updateWindowRegion();
}

void FloatingPetWindow::setAvatar(const QImage& image, int size)
{
    image_ = image;
    avatarSize_ = size;
    updateWindowRegion();
    update();
}

void FloatingPetWindow::setModes(const QList<DesktopPetMode>& modes)
{
    modes_ = modes;
}

void FloatingPetWindow::setMode(DesktopPetMode mode)
{
    if (!isValidDesktopPetMode(mode) || mode_ == mode) { return; }
    const bool wasMonitoring = mode_.monitorsRules();
    mode_ = mode;
    update(avatarRect());
    if (wasMonitoring && !mode.monitorsRules()) { clearMessage(); }
    emit modeChanged(mode);
}

void FloatingPetWindow::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (image_.isNull()) {
        return;
    }
    // Fit the ring inside the existing hit mask and leave transparent avatar pixels clear.
    const QRectF outer = QRectF(avatarRect()).adjusted(1, 1, -1, -1);
    const int thickness = qBound(3, qRound(avatarSize_ / 32.0), 5);
    const QRectF inner = outer.adjusted(thickness, thickness, -thickness, -thickness);
    const auto imagePath = cropPath(inner, true);
    painter.save();
    painter.setClipPath(imagePath);
    painter.drawImage(inner, image_);
    painter.restore();

    auto ring = cropPath(outer, true);
    ring.setFillRule(Qt::OddEvenFill);
    ring.addPath(imagePath);
    const QColor edge = qGray(mode_.color.rgb()) > 140
        ? QColor(0, 0, 0, 150) : QColor(255, 255, 255, 180);
    painter.setPen(QPen(edge, 1));
    painter.setBrush(mode_.color);
    painter.drawPath(ring);
}
