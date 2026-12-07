#pragma once
#include <cstdint>
#include <functional>

#include <QObject>
#include <QPoint>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QStringList>
#include "features/quick_switch/quick_switch_config.h"
#include "features/quick_switch/radial_switch_candidates.h"
#include "platform/window_info.h"
class QWidget;
class QTimer;
class QuickSwitchService;
class WindowCatalog;
class RadialSwitchOverlay;
class AccountSwitchController final : public QObject {
    Q_OBJECT
public:
    // The activator returns the observed foreground window.
    using ActivateWindow = std::function<std::uintptr_t(std::uintptr_t)>;

    AccountSwitchController(ActivateWindow activateWindow, WindowCatalog& catalog,
        const QuickSwitchConfig& config, QuickSwitchService& service, QWidget* host);
    ~AccountSwitchController() override;
    void stop();
    void setInputCaptureActive(bool active);
    RadialSwitchOverlay* overlay() const noexcept;
    void switchEveClient(bool next, quintptr foregroundHwnd);
    void setAccountTriggers(const QHash<quintptr, QStringList>& triggers);
    void beginRadialSwitchHold(quint64 sessionId, quintptr foregroundHwnd);
    void endRadialSwitchHold(
        quint64 sessionId,
        bool heldLongEnough,
        bool foregroundStillMatches,
        bool cancelled,
        quintptr foregroundHwnd);
    void showRadialSwitchWheel();
    void showRadialAccountPositionPreview(const QString& windowTitle);
    void updateRadialSwitchWheelCursor();
    void cancelRadialSwitchInteraction();
    void activateRadialSwitchClient(const WindowInfo& client, quintptr sourceHwnd);
signals:
    void accountPositionSelected(const QString& title, int position);
private:
    friend class MainWindowTest;
    void recordForegroundVisit();
    QList<WindowInfo> triggerCandidates(const QList<WindowInfo>& clients) const;
    ActivateWindow activateWindow_;
    WindowCatalog& catalog_;
    const QuickSwitchConfig& config_;
    QuickSwitchService& quickSwitchService_;
    RadialSwitchOverlay* radialSwitchOverlay_{};
    QTimer* radialSwitchHoldTimer_{};
    QTimer* radialSwitchCursorTimer_{};
    QTimer* foregroundVisitTimer_{};
    QElapsedTimer clock_;
    QElapsedTimer holdClock_;
    RadialSwitchCandidates radialCandidates_;
    bool stopped_{};
    bool quickSwitchCaptureActive_{};
    bool radialSwitchKeyHeld_{};
    bool radialSwitchCancelled_{};
    bool radialSwitchWheelVisible_{};
    quint64 radialSwitchSessionId_{};
    quintptr radialSwitchForegroundHwnd_{};
    quintptr radialSwitchOriginHwnd_{};
    QPoint radialSwitchAnchor_;
    QList<WindowInfo> radialSwitchClients_;
};
