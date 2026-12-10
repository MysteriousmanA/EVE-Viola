#pragma once

#include <QHash>
#include <QList>
#include <QPair>
#include <QString>

#include "config/config_types.h"

struct RuntimeColorRules {
    QList<ColorRule> rules;
    QHash<QString, QPair<int, int>> middleClickSwitches;
    // One definition-to-runtime map per input binding, including shared rules.
    QList<QHash<int, int>> chainNumbers;
};

class RuntimeColorRuleCompiler final {
public:
    // Each chain uses local rule numbers. The returned rules use stable runtime numbers.
    [[nodiscard]] RuntimeColorRules compile(const QList<QList<ColorRule>>& chains);

private:
    struct RuleIdentity {
        ColorRule definition;
        int runtimeNumber;
    };

    QList<RuleIdentity> previousIdentities_;
    int nextRuntimeNumber_{1};
};
