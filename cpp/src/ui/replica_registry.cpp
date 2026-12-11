#include "ui/replica_registry.h"

#include "ui/replica_row.h"
#include "ui/replica_window.h"

ReplicaWindow* ReplicaRegistry::window(ReplicaId id) const
{
    const auto it = entries_.constFind(id);
    return it == entries_.cend() ? nullptr : it->window.data();
}

ReplicaRow* ReplicaRegistry::row(ReplicaId id) const
{
    const auto it = entries_.constFind(id);
    return it == entries_.cend() ? nullptr : it->row.data();
}

QList<ReplicaWindow*> ReplicaRegistry::windows() const
{
    QList<ReplicaWindow*> result;
    result.reserve(entries_.size());
    for (const auto& entry : entries_) {
        if (entry.window) { result.append(entry.window.data()); }
    }
    return result;
}

QList<ReplicaRow*> ReplicaRegistry::rows() const
{
    QList<ReplicaRow*> result;
    result.reserve(entries_.size());
    for (const auto& entry : entries_) {
        if (entry.row) { result.append(entry.row.data()); }
    }
    return result;
}
