#include "platform/frontmost_window_monitor.h"

#include <QHash>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#include <cwchar>
#include <iterator>

namespace {

struct Search {
    const QSet<std::uintptr_t>& eveWindows;
    QHash<QString, RECT> remaining;
    QSet<QString> screens;
};

BOOL CALLBACK collectMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, reinterpret_cast<MONITORINFO*>(&info))) {
        reinterpret_cast<Search*>(data)->remaining.insert(
            QString::fromWCharArray(info.szDevice), info.rcMonitor);
    }
    return TRUE;
}

bool isApplicationWindow(HWND hwnd)
{
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd) || hwnd == GetShellWindow()) {
        return false;
    }
    // Viola's replicas and partition overlays are tool windows. Counting
    // the overlay itself would make the lines repeatedly hide and reappear.
    const auto style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((style & WS_EX_NOACTIVATE)
        || ((style & WS_EX_TOOLWINDOW) && !(style & WS_EX_APPWINDOW))) {
        return false;
    }
    wchar_t name[64]{};
    GetClassNameW(hwnd, name, static_cast<int>(std::size(name)));
    if (std::wcscmp(name, L"Shell_TrayWnd") == 0
        || std::wcscmp(name, L"Shell_SecondaryTrayWnd") == 0
        || std::wcscmp(name, L"WorkerW") == 0) {
        return false;
    }
    DWORD cloaked{};
    return FAILED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)))
        || !cloaked;
}

BOOL CALLBACK visitWindow(HWND hwnd, LPARAM data)
{
    if (!isApplicationWindow(hwnd)) {
        return TRUE;
    }
    // Both rectangles are native pixels. The visible frame excludes invisible
    // resize borders that can extend onto a neighbour when maximized.
    RECT frame{};
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame)))
        && !GetWindowRect(hwnd, &frame)) {
        return TRUE;
    }
    auto& search = *reinterpret_cast<Search*>(data);
    const bool eve = search.eveWindows.contains(reinterpret_cast<std::uintptr_t>(hwnd));
    // EnumWindows visits front to back. The first application on each
    // monitor decides that monitor, including windows spanning two screens.
    for (auto it = search.remaining.begin(); it != search.remaining.end();) {
        RECT intersection{};
        if (!IntersectRect(&intersection, &frame, &it.value())) {
            ++it;
            continue;
        }
        if (eve) {
            search.screens.insert(it.key());
        }
        it = search.remaining.erase(it);
    }
    return !search.remaining.isEmpty();
}

// Out-of-context callbacks run on the installing thread. WinEvent supplies
// the hook handle but has no user data parameter.
thread_local QHash<HWINEVENTHOOK, QTimer*> refreshTimers;

void CALLBACK windowChanged(HWINEVENTHOOK hook, DWORD event, HWND hwnd,
    LONG object, LONG child, DWORD, DWORD)
{
    if (event >= EVENT_OBJECT_CREATE) {
        const bool desktopOrder = event == EVENT_OBJECT_REORDER && hwnd == GetDesktopWindow();
        if (!desktopOrder && (object != OBJID_WINDOW || child != CHILDID_SELF
            || (hwnd && (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CHILD)))) {
            return;
        }
    }
    if (auto* timer = refreshTimers.value(hook); timer && !timer->isActive()) {
        timer->start();
    }
}

void watch(DWORD first, DWORD last, QTimer* timer)
{
    if (auto hook = SetWinEventHook(first, last, nullptr, windowChanged, 0, 0, WINEVENT_OUTOFCONTEXT)) {
        refreshTimers.insert(hook, timer);
    }
}

} // namespace
#endif

FrontmostWindowMonitor::FrontmostWindowMonitor(QObject* parent)
    : QObject(parent)
{
    pendingRefresh_.setSingleShot(true);
    pendingRefresh_.setInterval(60);
    connect(&pendingRefresh_, &QTimer::timeout, this, &FrontmostWindowMonitor::refresh);
#ifdef Q_OS_WIN
    watch(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, &pendingRefresh_);
    watch(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, &pendingRefresh_);
    watch(EVENT_OBJECT_SHOW, EVENT_OBJECT_REORDER, &pendingRefresh_);
    watch(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, &pendingRefresh_);
#endif
}

FrontmostWindowMonitor::~FrontmostWindowMonitor()
{
#ifdef Q_OS_WIN
    for (auto hook : refreshTimers.keys(&pendingRefresh_)) {
        refreshTimers.remove(hook);
        UnhookWinEvent(hook);
    }
#endif
}

void FrontmostWindowMonitor::setEveWindows(const QList<WindowInfo>& windows)
{
    eveWindows_.clear();
    for (const auto& window : windows) {
        eveWindows_.insert(window.hwnd);
    }
    // The periodic catalog refresh also covers missed or unavailable hooks.
    refresh();
}

void FrontmostWindowMonitor::refresh()
{
    pendingRefresh_.stop();
    QSet<QString> screens;
#ifdef Q_OS_WIN
    if (!eveWindows_.isEmpty()) {
        Search search{eveWindows_, {}, {}};
        const auto data = reinterpret_cast<LPARAM>(&search);
        EnumDisplayMonitors(nullptr, nullptr, collectMonitor, data);
        EnumWindows(visitWindow, data);
        screens = search.screens;
    }
#endif
    if (screens_ != screens) {
        screens_ = screens;
        emit frontmostEveScreensChanged(screens_);
    }
}
