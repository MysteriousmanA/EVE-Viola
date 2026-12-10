#pragma once
#include "config/config_types.h"

struct LogicBindingPlan {
    QList<ColorRule> rules;
    QList<ReplicaConfig> windows;
    QString error;
};
LogicBindingPlan planLogicBinding(const LogicBindingConfig& binding,
    const QList<ColorRule>& definitions, const QList<ReplicaConfig>& templates, int firstRuntimeNumber);
void migrateLogicBindings(AppConfig& config);
QString logicRegionPresetId(const QString& name);
QHash<QString, QString> logicRegionPresetNames(const QList<RegionPreset>& presets);
QList<ReplicaConfig> logicRegionTemplates(const QList<RegionPreset>& presets);
QList<ReplicaConfig> logicRegionTemplates(const QList<RegionPreset>& presets,
    const QList<PixelColorTarget>& defaults);
void migrateLogicRegionReferences(AppConfig& config);
