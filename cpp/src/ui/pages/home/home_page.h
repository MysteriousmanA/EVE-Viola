#pragma once
#include <QWidget>
#include "config/config_types.h"
class QLabel;
class QButtonGroup;
class QRadioButton;
class QCheckBox;
class QComboBox;
class QVBoxLayout;

struct HomeOptions
{
    bool useGraphicsCapture;
    bool keepInTray;
    bool restoreWindowsWithGame;
    bool raiseReplicaOnClick;
    AppTheme theme{AppTheme::Black};
};

class HomePage final : public QWidget
{
    Q_OBJECT
  public:
    explicit HomePage(QWidget *parent = nullptr);
    void setOptions(HomeOptions options);
    void setPresets(const std::array<PresetConfig, kPresetCount> &presets, int defaultPresetSlot);
    QLabel *countLabel() const noexcept { return countLabel_; }
    void setReplicaCount(int count);
    void setSamplingActive(bool active);
    void setCaptureStatus(const QString &message);
  signals:
    void createRequested();
    void closeAllRequested();
    void keepInTrayChanged(bool checked);
    void graphicsCaptureChanged(bool enabled);
    void themeChanged(AppTheme theme);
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
    QComboBox *themeChoice_{};
    QLabel *captureStatus_{};
    bool samplingActive_{};
    QString lastCaptureStatus_;
    QCheckBox *restoreWindowsWithGameCheckBox_{};
    QCheckBox *raiseReplicaOnClickCheckBox_{};
};
