#pragma once

#include <cstdint>

#include <QMetaType>
#include <QString>

struct WindowInfo {
    std::uintptr_t hwnd{};
    QString title;
    // Native enumeration verifies exefile.exe before returning each EVE window.
    QString processName{QStringLiteral("exefile.exe")};

    friend bool operator==(const WindowInfo&, const WindowInfo&) = default;
};

Q_DECLARE_METATYPE(WindowInfo)
