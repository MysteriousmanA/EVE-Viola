#pragma once
#include <cstdint>
#include <exception>
#include <functional>
#include <optional>

#include <QList>
#include <QObject>

#include "platform/window_info.h"

class QTimer;

struct WindowSnapshot {
    QList<WindowInfo> windows;
    // On failure the list is the last successful result and cannot establish absence.
    bool available{false};
};

class WindowCatalog final : public QObject {
    Q_OBJECT
public:
    static constexpr int kSnapshotLifetimeMs = 1500;
    using Enumerate = std::function<QList<WindowInfo>()>;
    using Clock = std::function<qint64()>;
    explicit WindowCatalog(Enumerate enumerate, Clock clock = {}, QObject* parent = nullptr);
    [[nodiscard]] WindowSnapshot snapshot(bool forceRefresh = false);
    [[nodiscard]] QList<WindowInfo> windows(bool forceRefresh = false);
    [[nodiscard]] bool isWindowPresent(std::uintptr_t hwnd);
    void setMonitoring(bool enabled);
signals:
    void refreshed(const WindowSnapshot& snapshot);
    void refreshFailed(const QString& message);
private:
    static constexpr int kPresenceLifetimeMs = 2000;
    void refresh(qint64 now);
    Enumerate enumerate_;
    Clock clock_;
    QList<WindowInfo> windows_;
    std::optional<qint64> refreshedAt_;
    std::optional<qint64> lastAttemptAt_;
    std::exception_ptr lastRefreshError_;
    QTimer* timer_{};
};
