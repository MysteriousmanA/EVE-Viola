#include "features/color_rule/runtime_color_rule_compiler.h"

#include <algorithm>
#include <utility>

namespace {

ColorRule normalizedRule(const ColorRule& rule, const QHash<int, int>& definitionNumbers)
{
    auto definition = rule;
    definition.number = rule.definitionNumber;
    definition.enabled = false;
    definition.jumpToRule = definitionNumbers.value(rule.jumpToRule);
    for (auto& setting : definition.windowSwitches) {
        setting.middleClickRule = definitionNumbers.value(setting.middleClickRule);
    }
    return definition;
}

} // namespace

RuntimeColorRules RuntimeColorRuleCompiler::compile(const QList<QList<ColorRule>>& chains)
{
    RuntimeColorRules result;
    QList<RuleIdentity> identities;
    for (const auto& chain : chains) {
        QHash<int, int> definitionNumbers;
        for (const auto& rule : chain) {
            definitionNumbers.insert(rule.number, rule.definitionNumber);
        }

        QHash<int, int> runtimeNumbers;
        const auto firstNewRule = result.rules.size();
        for (const auto& rule : chain) {
            auto definition = normalizedRule(rule, definitionNumbers);
            const auto matches = [&definition](const RuleIdentity& identity) {
                return identity.definition == definition;
            };
            // Bindings into the same chain share execution state when they share windows.
            const auto existing = std::find_if(identities.cbegin(), identities.cend(), matches);
            if (existing != identities.cend()) {
                runtimeNumbers.insert(rule.number, existing->runtimeNumber);
                continue;
            }

            const auto previous = std::find_if(previousIdentities_.cbegin(), previousIdentities_.cend(), matches);
            const int runtimeNumber = previous != previousIdentities_.cend()
                ? previous->runtimeNumber : nextRuntimeNumber_++;
            identities.append({std::move(definition), runtimeNumber});
            runtimeNumbers.insert(rule.number, runtimeNumber);
            result.rules.append(rule);
            result.rules.last().number = runtimeNumber;
        }

        auto& numbers = result.chainNumbers.emplaceBack();
        for (const auto& rule : chain) {
            numbers.insert(rule.definitionNumber, runtimeNumbers.value(rule.number));
        }

        // Every target in this chain now has a runtime number, including shared rules.
        for (auto index = firstNewRule; index < result.rules.size(); ++index) {
            auto& rule = result.rules[index];
            rule.jumpToRule = runtimeNumbers.value(rule.jumpToRule);
            for (auto& setting : rule.windowSwitches) {
                setting.middleClickRule = runtimeNumbers.value(setting.middleClickRule);
                if (setting.middleClickRule > 0 && !result.middleClickSwitches.contains(setting.replicaId)) {
                    result.middleClickSwitches.insert(setting.replicaId, {rule.number, setting.middleClickRule});
                }
            }
        }
    }
    previousIdentities_ = std::move(identities);
    return result;
}
