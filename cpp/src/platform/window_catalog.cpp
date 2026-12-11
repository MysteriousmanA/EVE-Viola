#include "platform/window_catalog.h"
#include <chrono>
#include <algorithm>
#include <utility>
#include <QTimer>

namespace {

qint64 steadyClockMilliseconds()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

WindowCatalog::WindowCatalog(Enumerate enumerate, Clock clock, QObject* parent)
    : QObject(parent)
    , enumerate_(std::move(enumerate))
    , clock_(clock ? std::move(clock) : Clock{steadyClockMilliseconds})
{
    timer_ = new QTimer(this);
    timer_->setInterval(5000);
    connect(timer_, &QTimer::timeout, this, [this] {
        const auto current = snapshot(true);
        if (current.available) { emit refreshed(current); }
    });
}
void WindowCatalog::refresh(qint64 now)
{
    // Date every shared presence result (including failures) from the actual
    // enumeration. Reading a cached UI snapshot must never extend its lifetime.
    lastAttemptAt_ = now;
    try {
        windows_ = enumerate_();
    } catch (...) {
        lastRefreshError_ = std::current_exception();
        throw;
    }
    refreshedAt_ = now;
    lastRefreshError_ = nullptr;
}
WindowSnapshot WindowCatalog::snapshot(bool forceRefresh)
{
    try {
        // windows() can still serve its unexpired cache after a failed forced refresh.
        return {windows(forceRefresh || lastRefreshError_), true};
    } catch (const std::exception& error) {
        const WindowSnapshot fallback{windows_, false};
        emit refreshFailed(QString::fromUtf8(error.what()));
        return fallback;
    }
}
QList<WindowInfo> WindowCatalog::windows(bool forceRefresh)
{
    const auto now = clock_();
    if (forceRefresh || !refreshedAt_ || now - *refreshedAt_ >= kSnapshotLifetimeMs) {
        refresh(now);
    }
    return windows_;
}
bool WindowCatalog::isWindowPresent(std::uintptr_t hwnd)
{
    const auto now = clock_();
    if (!lastAttemptAt_ || now - *lastAttemptAt_ >= kPresenceLifetimeMs) {
        refresh(now);
    }
    if (lastRefreshError_) { std::rethrow_exception(lastRefreshError_); }
    return std::any_of(windows_.cbegin(), windows_.cend(),
        [hwnd](const WindowInfo& window) { return window.hwnd == hwnd; });
}
void WindowCatalog::setMonitoring(bool enabled)
{
    if (timer_->isActive() == enabled) { return; }
    if (enabled) { timer_->start(); }
    else { timer_->stop(); }
}
