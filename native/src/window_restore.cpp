#include "window_restore.h"

#include <algorithm>
#include <mutex>
#include <new>
#include <unordered_map>

namespace eve_viola::native_detail {
namespace {

struct Owner {
    DWORD process{};
    DWORD thread{};
    bool operator==(const Owner&) const = default;
};

Owner owner_of(HWND window) {
    Owner owner;
    owner.thread = GetWindowThreadProcessId(window, &owner.process);
    return owner;
}

struct Placement {
    HMONITOR monitor{};
    RECT normal{};
    bool maximized{};
};

struct WindowState {
    Owner owner;
    Placement last_visible;
    bool dispatching{};
    bool queued{};
};

std::mutex states_mutex;
std::unordered_map<HWND, WindowState> states;

// Called under states_mutex. HWNDs can be recycled after a game exits.
WindowState& state_for(HWND window, Owner owner) {
    if (const auto it = states.find(window); it != states.end() && it->second.owner == owner) {
        return it->second;
    }
    std::erase_if(states, [](const auto& item) { return owner_of(item.first) != item.second.owner; });
    return states.insert_or_assign(window, WindowState{owner}).first->second;
}

void translate_normal_rect(RECT& rect, const MONITORINFO& from, const MONITORINFO& target,
                           bool tool_window) {
    // WINDOWPLACEMENT uses workspace coordinates except for tool windows.
    // Translate the origin only. Scaling the saved size would resize the game
    // a second time when Windows handles the monitor's DPI.
    const RECT origin = tool_window ? from.rcWork : from.rcMonitor;
    const RECT dest = tool_window ? target.rcWork : target.rcMonitor;
    const auto fit = [](LONG offset, LONG available) {
        return std::clamp(offset, 0L, std::max(0L, available));
    };
    const LONG x = dest.left + fit(rect.left - origin.left,
        target.rcWork.right - target.rcWork.left - (rect.right - rect.left));
    const LONG y = dest.top + fit(rect.top - origin.top,
        target.rcWork.bottom - target.rcWork.top - (rect.bottom - rect.top));
    OffsetRect(&rect, x - rect.left, y - rect.top);
}

bool prepare_placement(HWND window, const Placement& saved, WINDOWPLACEMENT current) {
    // A manual restore, move or resize between observations takes precedence.
    // Leave the native restore path untouched unless the maximized window's
    // normal rectangle would actually send it to a different monitor.
    const auto restore_monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    if (!saved.maximized || !(current.flags & WPF_RESTORETOMAXIMIZED)
        || !EqualRect(&saved.normal, &current.rcNormalPosition) || restore_monitor == saved.monitor) {
        return true;
    }
    MONITORINFO target{sizeof(target)};
    if (!GetMonitorInfoW(saved.monitor, &target)) {
        return true;  // Display disconnected. Keep Windows' fallback placement.
    }
    MONITORINFO from{sizeof(from)};
    if (!GetMonitorInfoW(restore_monitor, &from)) {
        return false;
    }
    const bool tool = (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0;
    translate_normal_rect(current.rcNormalPosition, from, target, tool);
    // Keep the window minimized while arming its next native restore. Showing
    // it maximized directly would activate a background preview.
    current.flags |= WPF_ASYNCWINDOWPLACEMENT | WPF_RESTORETOMAXIMIZED;
    return SetWindowPlacement(window, &current) != FALSE;
}

bool send_restore(HWND window, RestoreMode mode, const Placement& saved, bool& queued) {
    if (queued) {
        // Multiple replicas and a foreground click can race while the game is
        // busy. A second restore delivered after maximization unmaximizes it.
        // Only retry once the owner has processed earlier requests. Bound the
        // wait even if the game is hung, and recheck for a new minimize cycle.
        if (!SendMessageTimeoutW(window, WM_NULL, 0, 0,
                SMTO_ABORTIFHUNG | SMTO_BLOCK | SMTO_ERRORONEXIT, 32, nullptr)) {
            return IsWindow(window) != FALSE;
        }
        queued = false;
    }
    WINDOWPLACEMENT current{sizeof(current)};
    if (!GetWindowPlacement(window, &current)) {
        return false;
    }
    if (current.showCmd != SW_SHOWMINIMIZED) {
        return true;
    }
    if (!prepare_placement(window, saved, current)) {
        return false;
    }
    const bool background = mode == RestoreMode::background;
    const auto lower = [window] {
        return SetWindowPos(window, HWND_BOTTOM, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
    };
    if (background && !lower()) {
        return false;
    }
    const int command = background ? SW_SHOWNOACTIVATE
        : (current.flags & WPF_RESTORETOMAXIMIZED) ? SW_SHOWMAXIMIZED : SW_RESTORE;
    if (GetWindowThreadProcessId(window, nullptr) == GetCurrentThreadId()) {
        ShowWindow(window, command);
    } else {
        if (!ShowWindowAsync(window, command)) {
            return false;
        }
        queued = true;
    }
    return !background || lower();
}

}  // namespace

void observe_window_placement(HWND window) noexcept {
    const Owner owner = owner_of(window);
    WINDOWPLACEMENT placement{sizeof(placement)};
    if (!owner.thread || !GetWindowPlacement(window, &placement)
        || placement.showCmd == SW_SHOWMINIMIZED) {
        return;
    }
    const auto monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONULL);
    if (!monitor || IsIconic(window)) {
        return;
    }
    try {
        std::lock_guard lock(states_mutex);
        auto& state = state_for(window, owner);
        state.last_visible = {monitor, placement.rcNormalPosition, placement.showCmd == SW_SHOWMAXIMIZED};
        state.queued = false;
    } catch (const std::bad_alloc&) {
        // Observation is optional. Windows still maintains its own placement.
    }
}

bool restore_minimized_window(HWND window, RestoreMode mode) noexcept {
    if (!IsIconic(window)) {
        observe_window_placement(window);
        return true;
    }
    const Owner owner = owner_of(window);
    WindowState request;
    try {
        std::lock_guard lock(states_mutex);
        auto& state = state_for(window, owner);
        if (state.dispatching) {
            return true;
        }
        state.dispatching = true;
        request = state;
    } catch (const std::bad_alloc&) {
        return false;
    }
    // Never hold the registry lock across calls that can dispatch window messages.
    const bool ok = send_restore(window, mode, request.last_visible, request.queued);
    std::lock_guard lock(states_mutex);
    if (auto it = states.find(window); it != states.end() && it->second.owner == owner) {
        it->second.dispatching = false;
        it->second.queued = request.queued;
    }
    return ok;
}

}  // namespace eve_viola::native_detail
