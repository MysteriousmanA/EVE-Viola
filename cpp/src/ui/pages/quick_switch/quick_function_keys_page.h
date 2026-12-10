#pragma once

#include "ui/pages/quick_switch/key_capture_page.h"

struct AppConfig;
class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;

class QuickFunctionKeysPage final : public KeyCapturePage
{
    Q_OBJECT

  public:
    explicit QuickFunctionKeysPage(QWidget *parent = nullptr);
    void setConfig(const AppConfig &config);

  signals:
    void activateSourceChanged(bool enabled);
    void cooldownChanged(int milliseconds);
    void mouseQuietPeriodChanged(int milliseconds);
    void triggerSwitchKeyChanged(const QString &key);
    void triggerSwitchRecentSecondsChanged(int seconds);

  private:
    bool applyCapturedKey(QPushButton *button, const QString &key) override;
    void setTriggerSwitchKey(const QString &key);
    QCheckBox *activateSource_{};
    QDoubleSpinBox *cooldown_{};
    QDoubleSpinBox *mouseQuietPeriod_{};
    QLabel *triggerKeyLabel_{};
    QSpinBox *triggerRecentSeconds_{};
};
