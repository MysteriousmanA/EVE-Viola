#include "platform/window_catalog.h"
#include <chrono>
#include <algorithm>
#include <utility>
#include <QTimer>

WindowCatalog::WindowCatalog(NativeGateway& gateway, QObject* parent)
    : WindowCatalog([&gateway] { return gateway.listEveWindows(); }, [] {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }, parent)
{
}
WindowCatalog::WindowCatalog(Enumerate enumerate, Clock clock, QObject* parent)
    : QObject(parent), enumerate_(std::move(enumerate)), clock_(std::move(clock))
{
    timer_ = new QTimer(this);
    timer_->setInterval(5000);
    connect(timer_, &QTimer::timeout, this, [this] {
        try {
            static_cast<void>(windows(true));
            emit refreshed();
        } catch (const std::exception& error) {
            emit refreshFailed(QString::fromUtf8(error.what()));
        }
    });
}
QList<WindowInfo> WindowCatalog::windows(bool forceRefresh)
{
    const auto now = clock_();
    if (forceRefresh || !refreshedAt_ || now - *refreshedAt_ >= kSnapshotLifetimeMs) {
        QList<WindowInfo> snapshot;
        try { snapshot = enumerate_(); }
        catch (...) {
            presenceError_ = std::current_exception();
            throw;
        }
        windows_ = std::move(snapshot);
        refreshedAt_ = now;
        presenceError_ = nullptr;
    }
    return windows_;
}
bool WindowCatalog::isWindowPresent(std::uintptr_t hwnd)
{
    const auto now = clock_();
    if (!presenceCheckedAt_ || now - *presenceCheckedAt_ >= 2000) {
        presenceCheckedAt_ = now;
        try {
            // Reuse a recent UI refresh too. All replica timers share this
            // result, including failures, instead of enumerating independently.
            static_cast<void>(windows());
        } catch (...) {
            presenceError_ = std::current_exception();
        }
    }
    if (presenceError_) { std::rethrow_exception(presenceError_); }
    return std::any_of(windows_.cbegin(), windows_.cend(),
        [hwnd](const WindowInfo& window) { return window.hwnd == hwnd; });
}
void WindowCatalog::setMonitoring(bool enabled)
{
    if (enabled) { timer_->start(); }
    else { timer_->stop(); }
}
