#pragma once

#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QPen>
#include <QPixmap>

inline QIcon desktopPetModeIcon(const QColor& color)
{
    // Keep the small menu and combo swatches sharp on high-DPI screens.
    QPixmap swatch(48, 48);
    swatch.setDevicePixelRatio(3);
    swatch.fill(Qt::transparent);
    QPainter painter(&swatch);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor contrast = qGray(color.rgb()) > 140 ? Qt::black : Qt::white;
    painter.setPen(QPen(contrast, 1));
    painter.setBrush(color);
    painter.drawEllipse(QRectF(1.5, 1.5, 13, 13));
    painter.end();
    QIcon icon(swatch);

    // Some menu styles use the same space for the icon and the check mark.
    painter.begin(&swatch);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(contrast, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF check[]{{4.5, 8}, {7, 10.5}, {11.5, 5.5}};
    painter.drawPolyline(check, 3);
    painter.end();
    icon.addPixmap(swatch, QIcon::Normal, QIcon::On);
    return icon;
}
