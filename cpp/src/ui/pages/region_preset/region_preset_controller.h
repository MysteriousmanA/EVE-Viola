#pragma once
#include <functional>
#include <QObject>
#include "config/config_types.h"
class QWidget;
enum class RegionPresetEdit { Regions, Interval, Replace };

class RegionPresetController final : public QObject
{
    Q_OBJECT
  public:
    using RenamePreset = std::function<bool(int, const QString&)>;
    RegionPresetController(QList<RegionPreset>& presets, RenamePreset rename, QWidget* host);
    void saveRegionPreset(QRect region, int statisticsIntervalMs,
                          QMargins displayMargins);
    void updateRegions(const RegionPreset &original, const QRect &monitor, const QMargins &margins);
    void renameRegionPresetAt(int row);
    void deleteRegionPresetAt(int row);
    void updateRegionPresetInterval(int row, int milliseconds);
  signals:
    void presetsChanged();
    void presetEdited(const RegionPreset &preset, const QRect &previousMonitor, RegionPresetEdit edit);
    void presetRenamed(const QString &id, const QString &name);
    void persistRequested();
    void replicaPersistRequested();
    void statusMessage(const QString &message, int timeout);

  private:
    QList<RegionPreset>& presets_;
    RenamePreset rename_;
    QWidget *host_;
};
