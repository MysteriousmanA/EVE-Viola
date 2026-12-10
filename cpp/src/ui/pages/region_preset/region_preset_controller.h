#pragma once
#include <functional>
#include <QObject>
#include "config/config_types.h"
class QWidget;
class RegionPresetController final : public QObject
{
    Q_OBJECT
  public:
    using RenamePreset = std::function<bool(int, const QString&)>;
    RegionPresetController(QList<RegionPreset>& presets, RenamePreset rename, QWidget* host);
    void saveRegionPreset(const QRect &region, int statisticsIntervalMs,
                          QMargins displayMargins);
    void updateRegions(const RegionPreset &original, const QRect &monitor, const QMargins &margins);
    void renameRegionPresetAt(int row);
    void deleteRegionPresetAt(int row);
    void updateRegionPresetInterval(int row, int milliseconds);
  signals:
    void presetsChanged();
    void regionsChanged(const RegionPreset &preset, const QRect &previousMonitor);
    void presetRenamed(const QString &previousName, const QString &name);
    void persistRequested();
    void replicaPersistRequested();
    void presetReplaced(const QString &previousName, const RegionPreset &preset);
    void intervalChanged(const QString &name, int milliseconds);
    void statusMessage(const QString &message, int timeout);

  private:
    QList<RegionPreset>& presets_;
    RenamePreset rename_;
    QWidget *host_;
};
