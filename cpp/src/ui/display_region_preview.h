#pragma once

#include <cstdint>

#include <QDialog>

#include "config/config_types.h"

class DisplayRegionCanvas;
class StatisticsCoordinator;

class DisplayRegionPreview final : public QDialog {
public:
    DisplayRegionPreview(StatisticsCoordinator& frames, std::uintptr_t source, QSize sourceSize,
                         const RegionPreset& preset, QWidget* parent);
    QRect displayRegion() const;
    QRect monitorRegion() const;

private:
    DisplayRegionCanvas* canvas_{};
    quint64 request_{};
};
