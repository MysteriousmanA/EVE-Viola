#include "features/replica/statistics_result_recipients.h"

#include <utility>

void StatisticsResultRecipients::setHandler(
    ReplicaId id, QObject* owner, StatisticsResultHandler handler)
{
    const auto previous = recipients_.find(id);
    if (previous != recipients_.end()) {
        disconnect(previous->ownerDestroyed);
        recipients_.erase(previous);
    }
    if (!owner || !handler) { return; }

    const auto connection = connect(owner, &QObject::destroyed, this, [this, id] {
        const auto current = recipients_.find(id);
        // A queued notification from a retired owner can arrive after replacement.
        if (current != recipients_.end() && !current->owner) {
            recipients_.erase(current);
        }
    });
    recipients_.insert(id, {owner, std::move(handler), connection});
}

void StatisticsResultRecipients::deliver(
    ReplicaId id, const std::optional<PixelStatistics>& result)
{
    const auto recipient = recipients_.constFind(id);
    if (recipient == recipients_.cend() || !recipient->owner) { return; }
    // A handler can remove or replace itself while processing a result.
    const auto handler = recipient->handler;
    handler(result);
}
