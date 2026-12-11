#pragma once

#include <QHash>
#include <QPointer>

#include "features/replica/replica_manager.h"

class ReplicaLifecycleCoordinator;
class ReplicaRow;
class ReplicaWindow;

// Copies share the index until the next registration change. A list page may
// keep a snapshot while a window is being destroyed, so both references are weak.
class ReplicaRegistry final {
public:
    [[nodiscard]] ReplicaWindow* window(ReplicaId id) const;
    [[nodiscard]] ReplicaRow* row(ReplicaId id) const;
    [[nodiscard]] QList<ReplicaWindow*> windows() const;
    [[nodiscard]] QList<ReplicaRow*> rows() const;
    [[nodiscard]] qsizetype size() const noexcept { return entries_.size(); }
    [[nodiscard]] bool isEmpty() const noexcept { return entries_.isEmpty(); }

private:
    friend class ReplicaLifecycleCoordinator;
    struct Entry {
        QPointer<ReplicaWindow> window;
        QPointer<ReplicaRow> row;
    };
    QHash<ReplicaId, Entry> entries_;
};
