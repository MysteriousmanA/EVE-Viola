#pragma once
#include <QObject>
#include "features/region_preset/preset_service.h"
class QWidget;
class HomePage;
class HomeController final : public QObject
{
    Q_OBJECT
  public:
    HomeController(HomePage &page, PresetWorkspace workspace, QWidget *host);
    void setReplicaCount(int count) { replicaCount_ = count; }
    void refreshPresets();
  signals:
    void snapshotRequested();
    void rebuildRequested();
    void persistRequested();
    void closeAllRequested();

  private:
    void persistAndRefreshPresets();
    void savePresetTo(int slot);
    void renamePresetAt(int slot);
    void deletePresetAt(int slot);
    void setDefaultPresetSlot(int slot);
    void loadPreset(int slot);
    HomePage &page_;
    PresetWorkspace workspace_;
    QWidget *host_;
    int replicaCount_{};
};
