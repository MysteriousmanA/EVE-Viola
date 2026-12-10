#pragma once
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QSet>
#include "features/color_rule/account_trigger_history.h"
#include "features/color_rule/window_color_logic_engine.h"
#include "features/desktop_pet/desktop_pet_mode.h"
#include "runtime/color_logic_feedback.h"
#include "runtime/replica_color_logic_target.h"

class WindowColorLogicRuntime final : public QObject {
    Q_OBJECT
public:
    WindowColorLogicRuntime(AudioFeedbackManager& audio,
        QObject* parent = nullptr);
    void configure(const QList<ColorRule>& rules,
        const QHash<QString, QPair<int, int>>& middleClickSwitches = {});
    void attach(const QString& id, ReplicaColorLogicTarget* target);
    void detach(const QString& id);
    QString idForTarget(const ReplicaColorLogicTarget* target) const;
    [[nodiscard]] bool ruleActive(int number) const { return !stopped_ && engine_.ruleActive(number); }
    [[nodiscard]] bool ruleTriggered(int number) const {
        return !stopped_ && engine_.ruleTriggered(number, clock_.elapsed());
    }
    void transitionRules(const QSet<int>& stop, const QSet<int>& start);
    void setMode(DesktopPetMode mode);
    void stop();
signals:
    void accountTriggersChanged(const QHash<quintptr, QStringList>& triggers);
private:
    friend class MainWindowTest;
    struct Pending { ColorRule rule; QString target; bool executing{}; };
    [[nodiscard]] std::optional<quintptr> sourceForReplica(const QString& id) const;
    void refreshAccountTriggers();
    void syncSampling(const QString& id, ReplicaColorLogicTarget* target);
    void syncSampling();
    void observe(const QString& id, const PixelStatistics& statistics);
    void invalidate(const QString& id);
    void refresh();
    void scheduleExpiry();
    void execute(quint64 token);
    void finish(quint64 token, bool success);
    void cancel(quint64 token);
    void toggleRulesForWindow(const QString& id);
    ColorLogicFeedback feedback_;
    WindowColorLogicEngine engine_;
    QList<ColorRule> rules_;
    QHash<QString, QPair<int, int>> middleClickSwitches_;
    QSet<int> triggeredRules_;
    AccountTriggerHistory accountTriggerHistory_;
    QHash<QString, QPointer<ReplicaColorLogicTarget>> targets_;
    QHash<quint64, Pending> pending_;
    QElapsedTimer clock_;
    QTimer timer_;
    std::optional<qint64> scheduledExpiry_;
    DesktopPetMode mode_{DesktopPetMode::Resident};
    bool stopped_{};
    bool batchingRefresh_{};
};
