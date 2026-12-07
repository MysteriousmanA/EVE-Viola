#include "features/replica/replica_thumbnail_recovery.h"

void ReplicaThumbnailRecovery::reset() noexcept
{
    retryDeadline_.setRemainingTime(0);
    renewalSucceeded();
}

bool ReplicaThumbnailRecovery::recoverFromUpdateFailure(SourcePresence presence) noexcept
{
    // Failed enumeration leaves the source eligible for recovery.
    requestRenewal();
    return presence != SourcePresence::Missing;
}

bool ReplicaThumbnailRecovery::tryBeginRenewal() noexcept
{
    // DWM has no progress signal for a stale surface that accepts updates.
    if ((!renewalPending_ && !safetyDeadline_.hasExpired()) || !retryDeadline_.hasExpired()) {
        return false;
    }
    retryDeadline_.setRemainingTime(kRetryIntervalMs);
    return true;
}

void ReplicaThumbnailRecovery::renewalSucceeded() noexcept
{
    renewalPending_ = false;
    safetyDeadline_.setRemainingTime(kSafetyRenewalMs);
}
