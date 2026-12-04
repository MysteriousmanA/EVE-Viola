#pragma once

#include "native_platform.h"

namespace eve_viola::native_detail {

enum class RestoreMode { background, activate };

void observe_window_placement(HWND window) noexcept;
bool restore_minimized_window(HWND window, RestoreMode mode) noexcept;

}  // namespace eve_viola::native_detail
