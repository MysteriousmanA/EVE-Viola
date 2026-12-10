#pragma once

#include <memory>

#include <QObject>
#include <QString>
#include <QStringList>

inline constexpr int kTriggerSwitchHoldDurationMs = 300;

class ActivationCoordinator;
struct LogicShortcut;

class QuickSwitchService final : public QObject {
    Q_OBJECT

public:
    explicit QuickSwitchService(ActivationCoordinator& activation, QObject* parent = nullptr);
    ~QuickSwitchService() override;

    QuickSwitchService(const QuickSwitchService&) = delete;
    QuickSwitchService& operator=(const QuickSwitchService&) = delete;

    void start(
        const QStringList& previousKeys,
        const QStringList& nextKeys,
        const QString& triggerSwitchKey);
    void updateKeys(const QStringList& previousKeys, const QStringList& nextKeys);
    void updateTriggerSwitchKey(const QString& key);
    void updateLogicShortcuts(const QList<LogicShortcut>& shortcuts);
    void beginCapture();
    void cancelCapture();
    void stop();
    [[nodiscard]] bool isForegroundWindow(quintptr hwnd) const;
    [[nodiscard]] bool isTriggerSwitchHoldActive(quint64 sessionId) const;

signals:
    void switchRequested(bool next, quintptr foregroundHwnd);
    void logicShortcutPressed(int fromRule, int toRule, quintptr foregroundHwnd, bool requireTriggered = false);
    void triggerSwitchHoldStarted(quint64 sessionId, quintptr foregroundHwnd);
    void triggerSwitchHoldEnded(
        quint64 sessionId,
        bool heldLongEnough,
        bool foregroundStillMatches,
        bool cancelled,
        quintptr foregroundHwnd);
    void inputCaptured(const QString& key);
    void hookError(const QString& message);

private:
    friend class QuickSwitchServiceTest;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
