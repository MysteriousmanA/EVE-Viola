#pragma once

#include "config/config_types.h"

[[nodiscard]] bool addRegionPreset(QList<RegionPreset>& presets, RegionPreset preset);
// A rename also updates references in rules, bindings, live replicas and saved workspaces.
[[nodiscard]] bool renameRegionPreset(AppConfig& config, int index, const QString& name);
[[nodiscard]] bool removeRegionPreset(QList<RegionPreset>& presets, int index);
