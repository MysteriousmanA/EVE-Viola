#pragma once

#include "config/config_types.h"

class PresetService final {
public:
    static bool save(AppConfig& config, int slot, const QList<ReplicaConfig>& replicas);
    static bool load(AppConfig& config, int slot);
    static bool remove(AppConfig& config, int slot);
};
