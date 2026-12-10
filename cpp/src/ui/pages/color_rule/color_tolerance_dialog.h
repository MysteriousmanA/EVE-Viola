#pragma once

#include "config/config_types.h"

class QWidget;

[[nodiscard]] bool editColorTolerances(QWidget* parent, QList<PixelColorTarget>& defaults,
    QList<RegionPreset>& presets);
