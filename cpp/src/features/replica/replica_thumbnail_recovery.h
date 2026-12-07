#pragma once

#include <QDeadlineTimer>

class ReplicaThumbnailRecovery final {
public:
    enum class SourcePresence { Present, Missing, Unknown };

    static constexpr int kRetryIntervalMs = 2000;

    void reset() noexcept;
    void requestRenewal() noexcept { renewalPending_ = true; }
    [[nodiscard]] bool recoverFromUpdateFailure(SourcePresence presence) noexcept;
    [[nodiscard]] bool tryBeginRenewal() noexcept;
    void renewalSucceeded() noexcept;

private:
    friend class ReplicaWindowTest;

    static constexpr int kSafetyRenewalMs = 60000;
    bool renewalPending_{};
    QDeadlineTimer retryDeadline_{0};
    QDeadlineTimer safetyDeadline_{kSafetyRenewalMs};
};
