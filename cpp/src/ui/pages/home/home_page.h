#pragma once
#include <QWidget>
#include "config/config_types.h"
class QLabel;
class QButtonGroup;
class QRadioButton;
class QCheckBox;
class QComboBox;
class QVBoxLayout;
class HomePage final : public QWidget
{
    Q_OBJECT
  public:
    explicit HomePage(QWidget *parent = nullptr);
    void setConfig(const AppConfig &config);
    void setPresets(const AppConfig &config);
    QLabel *countLabel() const noexcept { return countLabel_; }
    void setReplicaCount(int count);
    void setSamplingActive(bool active);
    void setCaptureStatus(const QString &message);
  signals:
    void createRequested();
    void closeAllRequested();
    void keepInTrayChanged(bool checked);
    void graphicsCaptureChanged(bool enabled);
    void restoreWithGameChanged(bool checked);
    void raiseOnClickChanged(bool checked);
    void renamePresetRequested(int slot);
    void savePresetRequested(int slot);
    void loadPresetRequested(int slot);
    void deletePresetRequested(int slot);
    void defaultPresetRequested(int slot);

  private:
    void buildPresetBar(int slot, QVBoxLayout *parent);
    void refreshCaptureStatus();
    QLabel *countLabel_{};
    QButtonGroup *presetButtonGroup_{};
    QRadioButton *presetRadio_[kPresetCount]{};
    QLabel *presetNameLabel_[kPresetCount]{};
    QCheckBox *keepInTrayCheckBox_{};
    QComboBox *captureBackend_{};
    QLabel *captureStatus_{};
    bool samplingActive_{};
    QString lastCaptureStatus_;
    QCheckBox *restoreWindowsWithGameCheckBox_{};
    QCheckBox *raiseReplicaOnClickCheckBox_{};
};
