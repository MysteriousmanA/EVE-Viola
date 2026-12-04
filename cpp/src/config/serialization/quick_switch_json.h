#pragma once

#include "features/quick_switch/quick_switch_config.h"
#include <QJsonArray>
#include <QJsonObject>

namespace ConfigSerialization
{
[[nodiscard]] QList<RadialAccountConfig> parseRadialAccounts(const QJsonArray& array);
QJsonArray radialAccountsToJson(const QList<RadialAccountConfig>& configs);
void parseQuickSwitchConfig(const QJsonObject& object, QuickSwitchConfig& config);
QJsonObject quickSwitchConfigToJson(const QuickSwitchConfig& config);
} // namespace ConfigSerialization
