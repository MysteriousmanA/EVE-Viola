#include "app/activation_coordinator.h"
#include <algorithm>
#include <utility>
#include <chrono>
#include <QtConcurrent/QtConcurrentRun>
#include "config/app_config.h"
#include "platform/native_gateway.h"
namespace {
[[nodiscard]] std::int64_t steadyClockMilliseconds() noexcept
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

} // namespace

ActivationCoordinator::ActivationCoordinator(Activate activate, Clock clock, Diagnostics diagnostics)
    : activate_(std::move(activate))
    , clock_(clock ? std::move(clock) : Clock{steadyClockMilliseconds})
    , diagnostics_(std::move(diagnostics))
    , automaticActivationMouseQuietPeriodMs_(kDefaultAutomaticActivationMouseQuietPeriodMs)
{
}
ActivationCoordinator::~ActivationCoordinator()
{
    if (automaticActivationCancelled_) { automaticActivationCancelled_->store(true); }
    automaticActivation_.waitForFinished();
}

void ActivationCoordinator::collectAutomaticActivation()
{
    if (automaticActivation_.isFinished() && automaticActivation_.resultCount() > 0) {
        if (const auto completed = automaticActivation_.result()) {
            if (!lastCooldownActivation_ || *completed > *lastCooldownActivation_) {
                lastCooldownActivation_ = completed;
            }
        }
        automaticActivation_ = {};
        automaticActivationCancelled_.reset();
        automaticActivationReplicaId_ = 0;
    }
}
void ActivationCoordinator::noteInputPressed() noexcept
{
    lastInputActivityMs_.store(clock_());
    activeInputs_.fetch_add(1);
}

void ActivationCoordinator::noteInputReleased() noexcept
{
    lastInputActivityMs_.store(clock_());
    int activeInputs = activeInputs_.load();
    while (activeInputs > 0
           && !activeInputs_.compare_exchange_weak(
               activeInputs, activeInputs - 1)) {
    }
}

void ActivationCoordinator::setAutomaticActivationMouseQuietPeriodMs(
    int milliseconds) noexcept
{
    automaticActivationMouseQuietPeriodMs_.store(
        isValidAutomaticActivationMouseQuietPeriodMs(milliseconds)
            ? milliseconds
            : kDefaultAutomaticActivationMouseQuietPeriodMs);
}

bool ActivationCoordinator::hasRecentInputActivity() const noexcept
{
    if (activeInputs_.load() > 0) {
        return true;
    }

    const std::int64_t lastActivityMs =
        lastInputActivityMs_.load();
    const int quietPeriodMs = automaticActivationMouseQuietPeriodMs_.load();
    return lastActivityMs > 0
        && clock_() - lastActivityMs < quietPeriodMs;
}

void ActivationCoordinator::queueAutomaticActivation(
    std::uint64_t replicaId,
    std::uintptr_t hwnd,
    int cooldownMs,
    QString triggerEventId,
    QString smallWindowName,
    QString sourceWindowTitle)
{
    if (replicaId == 0 || hwnd == 0) {
        return;
    }
    const auto existing = pendingAutomaticActivations_.find(replicaId);
    if (existing != pendingAutomaticActivations_.end()) {
        reportOutcome(
            diagnostics_,
            replicaId,
            existing->second,
            QStringLiteral("skipped"),
            QStringLiteral("superseded_by_newer_trigger"));
    }
    pendingAutomaticActivations_[replicaId] = {
        hwnd,
        cooldownMs,
        std::move(triggerEventId),
        std::move(smallWindowName),
        std::move(sourceWindowTitle)};
}

void ActivationCoordinator::setAutomaticTriggerActive(
    std::uint64_t replicaId,
    bool active)
{
    if (replicaId == 0) {
        return;
    }
    if (active) {
        activeAutomaticTriggers_.insert(replicaId);
    } else {
        activeAutomaticTriggers_.erase(replicaId);
    }
}

void ActivationCoordinator::cancelAutomaticActivation(std::uint64_t replicaId)
{
    if (automaticActivationReplicaId_ == replicaId && automaticActivationCancelled_) {
        automaticActivationCancelled_->store(true);
    }
    const auto pending = pendingAutomaticActivations_.find(replicaId);
    if (pending != pendingAutomaticActivations_.end()) {
        reportOutcome(
            diagnostics_,
            replicaId,
            pending->second,
            QStringLiteral("skipped"),
            QStringLiteral("activation_cancelled"));
        pendingAutomaticActivations_.erase(pending);
    }
    activeAutomaticTriggers_.erase(replicaId);
}

void ActivationCoordinator::reportOutcome(
    const Diagnostics& diagnostics,
    std::uint64_t replicaId,
    const AutomaticActivationRequest& request,
    const QString& result,
    const QString& reason,
    const QJsonObject& windowStateBefore,
    std::optional<std::uintptr_t> activationCheckForegroundHwnd)
{
    if (diagnostics.writeOutcome) {
        diagnostics.writeOutcome({
            replicaId, request.hwnd, request.triggerEventId, request.smallWindowName,
            request.sourceWindowTitle, result, reason, activationCheckForegroundHwnd,
        }, windowStateBefore);
    }
}

void ActivationCoordinator::flushAutomaticActivations()
{
    flushAutomaticActivations(false);
}

void ActivationCoordinator::flushAutomaticActivationsAsync()
{
    flushAutomaticActivations(true);
}

void ActivationCoordinator::flushAutomaticActivations(bool asynchronous)
{
    collectAutomaticActivation();
    // Multiple replicas can schedule a flush in the same event-loop turn.
    if (pendingAutomaticActivations_.empty()) { return; }
    const QJsonObject windowStateBefore = !asynchronous && diagnostics_.captureBefore
        ? diagnostics_.captureBefore() : QJsonObject{};
    auto pending = std::move(pendingAutomaticActivations_);
    pendingAutomaticActivations_.clear();

    std::unordered_set<std::uint64_t> triggered = activeAutomaticTriggers_;
    for (const auto& [replicaId, request] : pending) {
        Q_UNUSED(request);
        triggered.insert(replicaId);
    }

    if (triggered.size() != 1 || pending.size() != 1) {
        for (const auto& [replicaId, request] : pending) {
            reportOutcome(
                diagnostics_,
                replicaId,
                request,
                QStringLiteral("skipped"),
                QStringLiteral("multiple_color_logic_windows_active"),
                windowStateBefore);
        }
        return;
    }

    const auto& [replicaId, request] = *pending.cbegin();
    if (hasRecentInputActivity()) {
        reportOutcome(
            diagnostics_,
            replicaId,
            request,
            QStringLiteral("skipped"),
            QStringLiteral("recent_input_activity"),
            windowStateBefore);
        return;
    }

    if (automaticActivation_.isRunning()) {
        reportOutcome(diagnostics_, replicaId, request, QStringLiteral("skipped"),
            QStringLiteral("activation_in_progress"), windowStateBefore);
        return;
    }
    if (asynchronous) {
        const auto now = clock_();
        if (request.cooldownMs > 0 && lastCooldownActivation_
            && now - *lastCooldownActivation_ < request.cooldownMs) {
            reportOutcome(diagnostics_, replicaId, request, QStringLiteral("skipped"),
                QStringLiteral("activation_cooldown"));
            return;
        }
        // Copy all worker inputs: policy and pending requests remain on the UI thread.
        automaticActivationReplicaId_ = replicaId;
        automaticActivationCancelled_ = std::make_shared<std::atomic<bool>>(false);
        automaticActivation_ = QtConcurrent::run(
            [activate = activate_, clock = clock_, diagnostics = diagnostics_, replicaId, request,
             cancelled = automaticActivationCancelled_]() -> std::optional<std::int64_t> {
                const auto before = diagnostics.captureBefore
                    ? diagnostics.captureBefore() : QJsonObject{};
                if (cancelled->load()) {
                    reportOutcome(diagnostics, replicaId, request, QStringLiteral("skipped"),
                        QStringLiteral("activation_cancelled"), before);
                    return std::nullopt;
                }
                try {
                    const auto observed = activate(request.hwnd);
                    const auto completed = clock();
                    reportOutcome(diagnostics, replicaId, request, QStringLiteral("success"),
                        {}, before, observed);
                    return completed;
                } catch (const NativeException& error) {
                    reportOutcome(diagnostics, replicaId, request, QStringLiteral("failed"),
                        QStringLiteral("%1 (status %2)").arg(error.operation()).arg(error.status()),
                        before, error.observedForegroundHwnd());
                    return std::nullopt;
                }
            });
        return;
    }

    std::uintptr_t activationCheckForegroundHwnd = 0;
    try {
        if (activateWindowWithCooldown(
                request.hwnd,
                request.cooldownMs,
                &activationCheckForegroundHwnd)) {
            reportOutcome(
                diagnostics_,
                replicaId,
                request,
                QStringLiteral("success"),
                QString{},
                windowStateBefore,
                activationCheckForegroundHwnd);
        } else {
            reportOutcome(
                diagnostics_,
                replicaId,
                request,
                QStringLiteral("skipped"),
                QStringLiteral("activation_cooldown"),
                windowStateBefore);
        }
    } catch (const NativeException& error) {
        reportOutcome(
            diagnostics_,
            replicaId,
            request,
            QStringLiteral("failed"),
            QStringLiteral("%1 (status %2)").arg(error.operation()).arg(error.status()),
            windowStateBefore,
            error.observedForegroundHwnd());
        throw;
    }
}

bool ActivationCoordinator::activateWindowWithCooldown(
    std::uintptr_t hwnd,
    int cooldownMs,
    std::uintptr_t* observedForegroundHwnd)
{
    collectAutomaticActivation();
    const auto now = clock_();
    if (cooldownMs > 0
        && lastCooldownActivation_.has_value()
        && (now - *lastCooldownActivation_)
            < cooldownMs) {
        return false;
    }

    const std::uintptr_t observed = activate_(hwnd);
    if (observedForegroundHwnd != nullptr) {
        *observedForegroundHwnd = observed;
    }
    lastCooldownActivation_ = now;
    return true;
}
