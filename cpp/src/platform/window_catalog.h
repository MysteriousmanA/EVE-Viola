#pragma once
#include <functional>
#include <exception>
#include <QObject>
#include "platform/native_gateway.h"

class QTimer;
class WindowCatalog final : public QObject {
    Q_OBJECT
public:
    static constexpr int kSnapshotLifetimeMs = 1500;
    using Enumerate = std::function<QList<WindowInfo>()>;
    using Clock = std::function<qint64()>;
    explicit WindowCatalog(NativeGateway& gateway, QObject* parent = nullptr);
    WindowCatalog(Enumerate enumerate, Clock clock, QObject* parent = nullptr);
    [[nodiscard]] QList<WindowInfo> windows(bool forceRefresh = false);
    [[nodiscard]] bool isWindowPresent(std::uintptr_t hwnd);
    void setMonitoring(bool enabled);
signals:
    void refreshed();
    void refreshFailed(const QString& message);
private:
    static constexpr int kPresenceLifetimeMs = 2000;
    void refresh(qint64 now);
    Enumerate enumerate_;
    Clock clock_;
    QList<WindowInfo> windows_;
    std::optional<qint64> refreshedAt_;
    std::optional<qint64> lastAttemptAt_;
    std::exception_ptr presenceError_;
    QTimer* timer_{};
};
