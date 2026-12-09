#pragma once

#include "features/quick_switch/quick_switch_config.h"
#include "platform/window_info.h"

[[nodiscard]] QString accountName(const QString& windowTitle);
[[nodiscard]] QStringList orderedCycleMembers(const CycleGroup& group, const QList<AccountConfig>& accounts);
[[nodiscard]] quintptr cycleTarget(const QList<WindowInfo>& clients, const QuickSwitchConfig& config,
                                  quintptr foreground, bool next);
[[nodiscard]] QList<WindowInfo> clientsByAccountName(QList<WindowInfo> clients);
