#include "ui/account_switch_controller.h"

#include <algorithm>
#include <exception>
#include <utility>
#include <QSet>

#include "features/quick_switch/account_order.h"
#include "features/quick_switch/quick_switch_service.h"
#include "platform/window_catalog.h"
#include "runtime/runtime_logger.h"

AccountSwitchController::AccountSwitchController(ActivateWindow activateWindow, IsForeground isForeground,
    IsHoldActive isHoldActive, WindowCatalog& catalog, const QuickSwitchConfig& config, QObject* parent)
    : QObject(parent)
    , activateWindow_(std::move(activateWindow))
    , isForeground_(std::move(isForeground))
    , isHoldActive_(std::move(isHoldActive))
    , catalog_(catalog)
    , config_(config)
{
    clock_.start();
    connect(&foregroundVisitTimer_, &QTimer::timeout, this, &AccountSwitchController::recordForegroundVisit);
    foregroundVisitTimer_.start(WindowCatalog::kSnapshotLifetimeMs);

    holdTimer_.setSingleShot(true);
    holdTimer_.setTimerType(Qt::PreciseTimer);
    connect(&holdTimer_, &QTimer::timeout, this, [this] {
        holdReady_ = true;
        tryTriggerSwitch(false);
    });
}

void AccountSwitchController::stop()
{
    stopped_ = true;
    foregroundVisitTimer_.stop();
    cancelHold();
}

void AccountSwitchController::setAccountTriggers(const QHash<quintptr, QStringList>& triggers)
{
    triggers_ = triggers;
    if (holdReady_) { tryTriggerSwitch(false); }
}

void AccountSwitchController::recordForegroundVisit()
{
    if (origin_ && !isForeground_(origin_)) { cancelHold(); }
    try {
        QSet<quintptr> available;
        for (const auto& client : catalog_.windows()) {
            available.insert(client.hwnd);
            if (isForeground_(client.hwnd)) {
                lastVisited_.insert(client.hwnd, clock_.elapsed());
            }
        }
        lastVisited_.removeIf([&available](QHash<quintptr, qint64>::iterator it) {
            return !available.contains(it.key());
        });
    } catch (const std::exception&) {
        // Keep visit history when enumeration fails temporarily.
    }
}

void AccountSwitchController::setInputCaptureActive(bool active)
{
    quickSwitchCaptureActive_ = active;
    if (active) { cancelHold(); }
}

void AccountSwitchController::activate(quintptr source, quintptr target)
{
    lastVisited_.insert(source, clock_.elapsed());
    if (activateWindow_(target) == target) {
        lastVisited_.insert(target, clock_.elapsed());
    }
}

void AccountSwitchController::switchEveClient(bool next, quintptr foregroundHwnd)
{
    if (stopped_ || quickSwitchCaptureActive_) { return; }
    try {
        const auto clients = catalog_.windows(config_.activeCycleGroup >= 0);
        const auto target = cycleTarget(clients, config_, foregroundHwnd, next);
        if (target) { activate(foregroundHwnd, target); }
    } catch (const std::exception& error) {
        RuntimeLogger::writeEvent(
            QStringLiteral("quick_switch_failed"),
            QJsonObject{
                {QStringLiteral("direction"), next ? QStringLiteral("next") : QStringLiteral("previous")},
                {QStringLiteral("foreground_hwnd"), RuntimeLogger::formatWindowHandle(foregroundHwnd)},
                {QStringLiteral("reason"), QString::fromUtf8(error.what())},
            });
    }
}

void AccountSwitchController::beginTriggerSwitchHold(quint64 sessionId, quintptr foregroundHwnd)
{
    if (stopped_ || quickSwitchCaptureActive_ || !sessionId || !foregroundHwnd) { return; }
    cancelHold();
    sessionId_ = sessionId;
    origin_ = foregroundHwnd;
    lastVisited_.insert(origin_, clock_.elapsed());
    holdTimer_.start(kTriggerSwitchHoldDurationMs);
}

void AccountSwitchController::endTriggerSwitchHold(quint64 sessionId, bool heldLongEnough,
    bool foregroundStillMatches, bool cancelled, quintptr foregroundHwnd)
{
    if (!sessionId || sessionId != sessionId_) { return; }
    // A busy UI can receive key-up before the hold timer runs. Trust the hook's elapsed time.
    if (heldLongEnough && foregroundStillMatches && !cancelled && foregroundHwnd == origin_) {
        tryTriggerSwitch(true);
    }
    cancelHold();
}

void AccountSwitchController::cancelHold()
{
    holdTimer_.stop();
    holdReady_ = false;
    sessionId_ = 0;
    origin_ = 0;
}

void AccountSwitchController::tryTriggerSwitch(bool released)
{
    if (!sessionId_ || (!released && !isHoldActive_(sessionId_))) { return; }
    holdTimer_.stop();
    if (!isForeground_(origin_)) {
        cancelHold();
        return;
    }
    if (triggers_.isEmpty()) { return; }

    try {
        // This shortcut always follows real account names, independently of nicknames and groups.
        const auto clients = clientsByAccountName(catalog_.windows(true));
        const auto current = std::ranges::find(clients, origin_, &WindowInfo::hwnd);
        if (current == clients.cend()) {
            cancelHold();
            return;
        }

        const auto now = clock_.elapsed();
        const auto exclusionMs = qBound(1, config_.triggerSwitchRecentSeconds, 3600) * 1000LL;
        qint64 retryMs = 0;
        const auto start = std::distance(clients.cbegin(), current);
        for (qsizetype offset = 1; offset < clients.size(); ++offset) {
            const auto target = clients.at((start + offset) % clients.size()).hwnd;
            if (target == origin_ || triggers_.value(target).isEmpty()) { continue; }
            const auto visit = lastVisited_.constFind(target);
            if (visit != lastVisited_.cend()) {
                const auto remaining = visit.value() + exclusionMs - now;
                if (remaining > 0) {
                    if (!retryMs || remaining < retryMs) { retryMs = remaining; }
                    continue;
                }
            }
            if (!released && !isHoldActive_(sessionId_)) { return; }
            const auto source = origin_;
            // Consume the session before activation, including any reentrant notifications.
            cancelHold();
            if (isForeground_(source)) { activate(source, target); }
            return;
        }
        if (!released && retryMs) { holdTimer_.start(static_cast<int>(retryMs)); }
    } catch (const std::exception& error) {
        cancelHold();
        RuntimeLogger::writeEvent(QStringLiteral("quick_switch_trigger_failed"),
            QJsonObject{{QStringLiteral("reason"), QString::fromUtf8(error.what())}});
    }
}
