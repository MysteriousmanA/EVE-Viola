#pragma once

#include <functional>

#include <QColor>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>

struct ColorRule;

struct WindowColorLogicVisualState {
    QColor borderColor;
    bool flashing{};
};

[[nodiscard]] QHash<QString, WindowColorLogicVisualState> windowColorLogicVisuals(
    const QList<ColorRule>& rules, const QSet<int>& triggeredRules,
    const std::function<bool(int)>& isRuleActive);
