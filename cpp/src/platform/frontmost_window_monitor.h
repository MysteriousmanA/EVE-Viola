#pragma once

#include <QObject>
#include <QSet>
#include <QTimer>

#include "platform/window_info.h"

// WindowCatalog verifies client identities. Changes in stacking order only
// need the cached handles, even when focus moves to a different monitor.
class FrontmostWindowMonitor final : public QObject {
    Q_OBJECT
public:
    explicit FrontmostWindowMonitor(QObject* parent = nullptr);
    ~FrontmostWindowMonitor() override;
    void setEveWindows(const QList<WindowInfo>& windows);

signals:
    void frontmostEveScreensChanged(const QSet<QString>& screens);

private:
    void refresh();

    QTimer pendingRefresh_;
    QSet<std::uintptr_t> eveWindows_;
    QSet<QString> screens_;
};
