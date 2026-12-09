#pragma once

#include <QWidget>

#include "config/config_types.h"

class QLabel;
class RegionPresetTable;

class RegionPresetPage final : public QWidget
{
    Q_OBJECT

  public:
    explicit RegionPresetPage(QWidget *parent = nullptr);
    void setPresets(const QList<RegionPreset> &presets);

  signals:
    void previewRequested(const RegionPreset& preset);
    void renameRequested(int row);
    void deleteRequested(int row);
    void statisticsIntervalChanged(int row, int milliseconds);

  private:
    QLabel *emptyState_{};
    RegionPresetTable *table_{};
};
