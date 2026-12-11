#pragma once

#include "config/config_types.h"
#include "platform/window_info.h"

inline bool matchesLogicBindingSource(const LogicBindingConfig& binding, const WindowInfo& source)
{
    return source.hwnd && !binding.sourceTitle.isEmpty() && source.title == binding.sourceTitle
        && source.processName.compare(binding.sourceProcessName, Qt::CaseInsensitive) == 0;
}

inline const WindowInfo* resolveLogicBindingSource(
    const LogicBindingConfig& binding, const QList<WindowInfo>& sources)
{
    const WindowInfo* result = nullptr;
    for (const auto& source : sources) {
        if (!matchesLogicBindingSource(binding, source)) { continue; }
        if (result) { return nullptr; }
        result = &source;
    }
    return result;
}
