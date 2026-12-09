#pragma once

#include "features/quick_switch/quick_switch_config.h"
#include <QJsonObject>

namespace ConfigSerialization
{
void parseQuickSwitchConfig(const QJsonObject& object, QuickSwitchConfig& config);
QJsonObject quickSwitchConfigToJson(const QuickSwitchConfig& config);
} // namespace ConfigSerialization
