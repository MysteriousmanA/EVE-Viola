#pragma once

#include <cstdint>
#include <functional>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>

#include "features/quick_switch/quick_switch_config.h"

class WindowCatalog;

class AccountSwitchController final : public QObject {
    Q_OBJECT
public:
    // The activator returns the observed foreground window.
    using ActivateWindow = std::function<std::uintptr_t(std::uintptr_t)>;
    using IsForeground = std::function<bool(quintptr)>;
    using IsHoldActive = std::function<bool(quint64)>;

    AccountSwitchController(ActivateWindow activateWindow, IsForeground isForeground,
        IsHoldActive isHoldActive, WindowCatalog& catalog, const QuickSwitchConfig& config,
        QObject* parent = nullptr);
    void stop();
    void setInputCaptureActive(bool active);
    void switchEveClient(bool next, quintptr foregroundHwnd);
    void setAccountTriggers(const QHash<quintptr, QStringList>& triggers);
    void beginTriggerSwitchHold(quint64 sessionId, quintptr foregroundHwnd);
    void endTriggerSwitchHold(quint64 sessionId, bool heldLongEnough, bool foregroundStillMatches,
                              bool cancelled, quintptr foregroundHwnd);

private:
    friend class MainWindowTest;
    void recordForegroundVisit();
    void cancelHold();
    void tryTriggerSwitch(bool released);
    void activate(quintptr source, quintptr target);

    ActivateWindow activateWindow_;
    IsForeground isForeground_;
    IsHoldActive isHoldActive_;
    WindowCatalog& catalog_;
    const QuickSwitchConfig& config_;
    QTimer foregroundVisitTimer_;
    QTimer holdTimer_;
    QElapsedTimer clock_;
    QHash<quintptr, qint64> lastVisited_;
    QHash<quintptr, QStringList> triggers_;
    bool stopped_{};
    bool quickSwitchCaptureActive_{};
    bool holdReady_{};
    quint64 sessionId_{};
    quintptr origin_{};
};
