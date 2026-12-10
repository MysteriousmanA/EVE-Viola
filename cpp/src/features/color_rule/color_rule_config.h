#pragma once

#include "config/config_types.h"
#include "features/color_rule/color_rule_actions.h"

[[nodiscard]] QString triggerConditionRelationName(TriggerConditionRelation relation);
[[nodiscard]] int addColorRule(QList<ColorRule>& rules, int& nextNumber, ColorRule rule);
[[nodiscard]] bool updateColorRule(QList<ColorRule>& rules, int number, ColorRule rule);
[[nodiscard]] bool removeColorRule(QList<ColorRule>& rules, int number);

// Assign stable window IDs and convert legacy per-window execution slots.
void migrateWindowColorLogic(AppConfig& config);
