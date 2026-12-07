#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <QStringList>

#include "platform/window_info.h"

class RadialSwitchCandidates final {
public:
    void setTriggerLabels(const QHash<quintptr, QStringList>& labels) { triggerLabels_ = labels; }
    [[nodiscard]] const QHash<quintptr, QStringList>& triggerLabels() const noexcept { return triggerLabels_; }

    // All timestamps are caller-supplied monotonic milliseconds.
    void recordVisit(quintptr hwnd, qint64 now);
    void forgetUnavailable(const QSet<quintptr>& available);
    [[nodiscard]] bool isEligible(quintptr hwnd, quintptr foregroundHwnd, int recentSeconds, qint64 now) const;
    [[nodiscard]] QList<WindowInfo> select(const QList<WindowInfo>& clients,
        quintptr foregroundHwnd, int recentSeconds, qint64 now) const;

private:
    QHash<quintptr, qint64> lastVisited_;
    QHash<quintptr, QStringList> triggerLabels_;
};
