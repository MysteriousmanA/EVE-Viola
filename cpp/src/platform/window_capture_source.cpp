#include "platform/window_capture_source.h"

#include <algorithm>

#include <QGuiApplication>
#include <QScreen>

#include "platform/window_info.h"

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
struct FrontmostEveWindowSearch {
    const QList<WindowInfo>* windows{};
    std::uintptr_t hwnd{};
};

BOOL CALLBACK findFrontmostEveWindow(HWND hwnd, LPARAM parameter)
{
    if (IsWindowVisible(hwnd) == FALSE || IsIconic(hwnd) != FALSE) {
        return TRUE;
    }
    auto* search = reinterpret_cast<FrontmostEveWindowSearch*>(parameter);
    const auto match = std::find_if(
        search->windows->cbegin(), search->windows->cend(), [hwnd](const WindowInfo& window) {
            return window.hwnd == reinterpret_cast<std::uintptr_t>(hwnd);
        });
    if (match == search->windows->cend()) {
        return TRUE;
    }
    search->hwnd = match->hwnd;
    return FALSE;
}
#endif

} // namespace

std::optional<WindowCaptureGeometry> locateWindowCaptureGeometry(std::uintptr_t hwnd)
{
#ifdef Q_OS_WIN
    const HWND nativeWindow = reinterpret_cast<HWND>(hwnd);
    if (nativeWindow == nullptr || IsWindow(nativeWindow) == FALSE) {
        return std::nullopt;
    }

    RECT clientRect{};
    POINT clientOrigin{};
    if (GetClientRect(nativeWindow, &clientRect) == FALSE
        || ClientToScreen(nativeWindow, &clientOrigin) == FALSE) {
        return std::nullopt;
    }
    const int clientWidth = clientRect.right - clientRect.left;
    const int clientHeight = clientRect.bottom - clientRect.top;
    if (clientWidth <= 0 || clientHeight <= 0) {
        return std::nullopt;
    }

    const HMONITOR monitor = MonitorFromWindow(nativeWindow, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW monitorInfo{};
    monitorInfo.cbSize = sizeof(monitorInfo);
    if (monitor == nullptr
        || GetMonitorInfoW(monitor, reinterpret_cast<LPMONITORINFO>(&monitorInfo)) == FALSE) {
        return std::nullopt;
    }

    const QString monitorName = QString::fromWCharArray(monitorInfo.szDevice);
    QScreen* screen = nullptr;
    for (QScreen* candidate : QGuiApplication::screens()) {
        if (candidate->name().compare(monitorName, Qt::CaseInsensitive) == 0) {
            screen = candidate;
            break;
        }
    }
    if (screen == nullptr || screen->devicePixelRatio() <= 0.0) {
        return std::nullopt;
    }

    const QRect nativeMonitorBounds(
        monitorInfo.rcMonitor.left,
        monitorInfo.rcMonitor.top,
        monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left,
        monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top);
    const QRect nativeClientBounds(
        clientOrigin.x,
        clientOrigin.y,
        clientWidth,
        clientHeight);
    const QPoint clientOffset = nativeClientBounds.topLeft() - nativeMonitorBounds.topLeft();
    const qreal ratio = screen->devicePixelRatio();
    const QPointF clientLogicalOrigin = QPointF(screen->geometry().topLeft())
        + QPointF(clientOffset.x() / ratio, clientOffset.y() / ratio);
    const QSizeF clientLogicalSize(clientWidth / ratio, clientHeight / ratio);

    return WindowCaptureGeometry{
        screen->geometry(),
        QRectF(clientLogicalOrigin, clientLogicalSize),
        nativeClientBounds,
        monitorName,
    };
#else
    Q_UNUSED(hwnd);
    return std::nullopt;
#endif
}

std::optional<std::uintptr_t> selectWindowCaptureSource(const QList<WindowInfo>& windows)
{
    if (windows.isEmpty()) {
        return std::nullopt;
    }
#ifdef Q_OS_WIN
    const auto foreground = reinterpret_cast<std::uintptr_t>(GetForegroundWindow());
    const auto activeMatch = std::find_if(
        windows.cbegin(), windows.cend(), [foreground](const WindowInfo& window) {
            return window.hwnd == foreground;
        });
    if (activeMatch != windows.cend()) {
        return activeMatch->hwnd;
    }

    FrontmostEveWindowSearch search{&windows, 0};
    static_cast<void>(EnumWindows(
        findFrontmostEveWindow,
        reinterpret_cast<LPARAM>(&search)));
    const auto frontmostMatch = std::find_if(
        windows.cbegin(), windows.cend(), [&search](const WindowInfo& window) {
            return window.hwnd == search.hwnd;
        });
    if (frontmostMatch != windows.cend()) {
        return frontmostMatch->hwnd;
    }
#endif
    return windows.front().hwnd;
}
