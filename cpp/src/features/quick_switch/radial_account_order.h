#pragma once

#include "features/quick_switch/quick_switch_config.h"

[[nodiscard]] QList<QString>
orderedRadialAccountTitles(const QStringList& liveWindowTitles,
                           const QList<RadialAccountConfig>& accountConfigs);

[[nodiscard]] QString radialAccountNickname(const QString& windowTitle,
                                            const QList<RadialAccountConfig>& accountConfigs);
