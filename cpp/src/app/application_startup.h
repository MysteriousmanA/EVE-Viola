#pragma once

#include <functional>
#include <optional>
#include <QString>

struct ApplicationServices;

// A failed load still starts the UI with protected configuration. Return the
// warning for presentation once the window is ready.
[[nodiscard]] std::optional<QString> startApplication(ApplicationServices& services,
    const std::function<void()>& prepareWindow, const std::function<void()>& applyPolicy);
