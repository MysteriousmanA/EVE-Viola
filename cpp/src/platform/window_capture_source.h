#pragma once

#include <cstdint>
#include <optional>

#include <QList>
#include <QRect>
#include <QRectF>
#include <QString>

struct WindowInfo;

struct WindowCaptureGeometry {
    QRect screenGeometry;
    QRectF clientGeometry;
    QRect nativeClientBounds;
    QString screenName;
};

[[nodiscard]] std::optional<WindowCaptureGeometry> locateWindowCaptureGeometry(std::uintptr_t hwnd);
[[nodiscard]] std::optional<std::uintptr_t> selectWindowCaptureSource(const QList<WindowInfo>& windows);
