#pragma once

#include <QHash>
#include <QList>
#include <QString>

struct ColorRule;
struct LogicBindingConfig;

struct ColorLogicRuleReference {
    int number;
    QString note;

    bool operator==(const ColorLogicRuleReference&) const = default;
};

// A bound window with a missing preset has an empty name and uses global tolerances.
[[nodiscard]] QHash<QString, QString> boundPresetNamesByWindow(
    const QList<LogicBindingConfig>& bindings, const QHash<QString, QString>& presetNames);
[[nodiscard]] QHash<QString, QList<ColorLogicRuleReference>> colorLogicReferencesByWindow(
    const QList<ColorRule>& rules);
