#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <QJsonObject>
#include <QString>
#include <QFuture>

// The application thread owns policy and pending requests; the async worker only
// receives copies of activation inputs. Input hooks update atomic activity state.
// Injected activation, clock and diagnostics callbacks must support worker-thread invocation.
class ActivationCoordinator final {
public:
    using Activate = std::function<std::uintptr_t(std::uintptr_t)>;
    using Clock = std::function<std::int64_t()>;
    struct Outcome {
        std::uint64_t replicaId{};
        std::uintptr_t targetHwnd{};
        QString triggerEventId;
        QString smallWindowName;
        QString targetWindowTitle;
        QString result;
        QString reason;
        std::optional<std::uintptr_t> observedForegroundHwnd;
    };

    struct Diagnostics {
        std::function<QJsonObject()> captureBefore;
        std::function<void(const Outcome&, const QJsonObject&)> writeOutcome;
    };

    explicit ActivationCoordinator(Activate activate, Clock clock = {}, Diagnostics diagnostics = {});
    ~ActivationCoordinator();
    void noteInputPressed() noexcept;
    void noteInputReleased() noexcept;
    void setAutomaticActivationMouseQuietPeriodMs(int milliseconds) noexcept;
    void queueAutomaticActivation(
        std::uint64_t replicaId,
        std::uintptr_t hwnd,
        int cooldownMs,
        QString triggerEventId = {},
        QString smallWindowName = {},
        QString sourceWindowTitle = {});
    void setAutomaticTriggerActive(std::uint64_t replicaId, bool active);
    void cancelAutomaticActivation(std::uint64_t replicaId);
    void flushAutomaticActivations();
    void flushAutomaticActivationsAsync();
    [[nodiscard]] bool activateWindowWithCooldown(
        std::uintptr_t hwnd,
        int cooldownMs,
        std::uintptr_t* observedForegroundHwnd = nullptr);
private:
    friend class ArchitectureServicesTest;
    struct AutomaticActivationRequest {
        std::uintptr_t hwnd{};
        int cooldownMs{};
        QString triggerEventId;
        QString smallWindowName;
        QString sourceWindowTitle;
    };

    static void reportOutcome(
        const Diagnostics& diagnostics,
        std::uint64_t replicaId,
        const AutomaticActivationRequest& request,
        const QString& result,
        const QString& reason,
        const QJsonObject& windowStateBefore = {},
        std::optional<std::uintptr_t> activationCheckForegroundHwnd = std::nullopt);
    void flushAutomaticActivations(bool asynchronous);
    void collectAutomaticActivation();
    [[nodiscard]] bool hasRecentInputActivity() const noexcept;

    Activate activate_;
    Clock clock_;
    Diagnostics diagnostics_;
    QFuture<std::optional<std::int64_t>> automaticActivation_;
    std::shared_ptr<std::atomic<bool>> automaticActivationCancelled_;
    std::uint64_t automaticActivationReplicaId_{};
    std::atomic<int> activeInputs_{};
    std::atomic<std::int64_t> lastInputActivityMs_{};
    std::atomic<int> automaticActivationMouseQuietPeriodMs_{};
    std::optional<std::int64_t> lastCooldownActivation_;
    std::unordered_map<std::uint64_t, AutomaticActivationRequest>
        pendingAutomaticActivations_;
    std::unordered_set<std::uint64_t> activeAutomaticTriggers_;
};
