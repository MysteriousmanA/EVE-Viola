#pragma once

#include "features/quick_switch/quick_switch_config.h"
#include <optional>

[[nodiscard]] QString quickSwitchKeyboardKey(int virtualKey, bool extended);
[[nodiscard]] std::optional<QuickSwitchKeyboardInput> quickSwitchKeyboardInput(const QString& key);
[[nodiscard]] QString normalizeQuickSwitchKey(const QString& key);
[[nodiscard]] bool isValidQuickSwitchKey(const QString& key);
[[nodiscard]] bool isLogicShortcutKey(const QString& key);
[[nodiscard]] QList<LogicShortcut> normalizeLogicShortcuts(const QList<LogicShortcut>& shortcuts);
[[nodiscard]] QStringList normalizeQuickSwitchKeys(const QStringList& values,
                                                   const QStringList& excluded = {});
