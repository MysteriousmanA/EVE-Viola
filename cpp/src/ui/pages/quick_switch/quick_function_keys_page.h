#pragma once

#include "features/quick_switch/quick_switch_config.h"
#include "ui/pages/quick_switch/key_capture_page.h"

struct ColorRule;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QSpinBox;
class QVBoxLayout;

class QuickFunctionKeysPage final : public KeyCapturePage
{
    Q_OBJECT

  public:
    explicit QuickFunctionKeysPage(QWidget *parent = nullptr);
    void setAutomaticActivation(bool enabled, int cooldownMs, int mouseQuietPeriodMs);
    void setTriggerSwitch(const QString &key, int recentSeconds);
    void setLogicRules(const QList<ColorRule> &rules, const QList<LogicShortcut> &shortcuts);

  signals:
    void activateSourceChanged(bool enabled);
    void cooldownChanged(int milliseconds);
    void mouseQuietPeriodChanged(int milliseconds);
    void triggerSwitchKeyChanged(const QString &key);
    void triggerSwitchRecentSecondsChanged(int seconds);
    void logicShortcutsChanged(const QList<LogicShortcut> &shortcuts);

  private:
    bool applyCapturedKey(QPushButton *button, const QString &key) override;
    void setTriggerSwitchKey(const QString &key);
    void buildLogicShortcuts(QVBoxLayout *layout);
    LogicShortcut pendingShortcut() const;
    void updateShortcutEditor();
    void refreshShortcutList();
    QCheckBox *activateSource_{};
    QDoubleSpinBox *cooldown_{};
    QDoubleSpinBox *mouseQuietPeriod_{};
    QLabel *triggerKeyLabel_{};
    QSpinBox *triggerRecentSeconds_{};
    QButtonGroup *modifiers_{};
    QPushButton *listenLogicKey_{};
    QLabel *logicKeyLabel_{};
    QComboBox *fromRule_{};
    QCheckBox *requireTriggered_{};
    QComboBox *toRule_{};
    QPushButton *addShortcut_{};
    QLabel *shortcutHint_{};
    QListWidget *shortcutList_{};
    QPushButton *removeShortcut_{};
    QString logicKey_;
    QList<LogicShortcut> shortcuts_;
};
