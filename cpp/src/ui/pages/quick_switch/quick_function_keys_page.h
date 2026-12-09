#pragma once

#include "features/quick_switch/quick_switch_config.h"
#include "ui/pages/quick_switch/key_capture_page.h"

class QLabel;
class QSpinBox;

class QuickFunctionKeysPage final : public KeyCapturePage
{
    Q_OBJECT

  public:
    explicit QuickFunctionKeysPage(QWidget *parent = nullptr);
    void setTriggerSwitchKey(const QString &key);
    void setTriggerSwitchRecentSeconds(int seconds);

  signals:
    void triggerSwitchKeyChanged(const QString &key);
    void triggerSwitchRecentSecondsChanged(int seconds);

  private:
    bool applyCapturedKey(QPushButton *button, const QString &key) override;
    QLabel *triggerKeyLabel_{};
    QSpinBox *triggerRecentSeconds_{};
};
