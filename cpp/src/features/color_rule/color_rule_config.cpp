#include "features/color_rule/color_rule_config.h"
#include <QUuid>
#include <QSet>

QString triggerConditionRelationName(TriggerConditionRelation relation)
{
    return relation == TriggerConditionRelation::Or
        ? QStringLiteral("或（任一满足）") : QStringLiteral("与（同时满足）");
}

int addColorRule(QList<ColorRule>& rules, int& nextNumber, ColorRule rule)
{
    int number = qMax(1, nextNumber);
    for (const auto& current : rules) {
        number = qMax(number, current.number + 1);
    }
    rule.number = number;
    rules.append(std::move(rule));
    nextNumber = number + 1;
    return number;
}

bool updateColorRule(QList<ColorRule>& rules, int number, ColorRule rule)
{
    for (auto& current : rules) {
        if (current.number == number) {
            rule.number = number;
            current = std::move(rule);
            return true;
        }
    }
    return false;
}

bool removeColorRule(QList<ColorRule>& rules, int number)
{
    for (int index = 0; index < rules.size(); ++index) {
        if (rules[index].number == number) {
            rules.removeAt(index);
            return true;
        }
    }
    return false;
}

void migrateWindowColorLogic(AppConfig& config)
{
    const auto originalRules = config.colorRules;
    QSet<int> claimed;
    const auto migrate = [&](QList<ReplicaConfig>& replicas) {
        QSet<QString> ids;
        for (auto& replica : replicas) {
            if (replica.id.isEmpty() || ids.contains(replica.id)) {
                replica.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            }
            ids.insert(replica.id);
            int migrated[2]{};
            for (int slot = 0; slot < 2; ++slot) {
                for (const auto& original : originalRules) {
                    if (original.number != replica.colorLogicSlotRule[slot]) { continue; }
                    ColorRule rule = original;
                    rule.windowConditions.clear();
                    for (auto condition : {original.triggerCondition1, original.triggerCondition2}) {
                        if (!condition.isEmpty()) {
                            condition.replicaId = replica.id;
                            rule.windowConditions.append(condition);
                        }
                    }
                    rule.targetReplicaId = replica.id;
                    rule.enabled = replica.colorLogicEnabled && replica.activeColorLogicSlot == slot + 1;
                    rule.note += QStringLiteral(" · %1 / %2").arg(replica.sourceTitle).arg(slot + 1);
                    if (!claimed.contains(original.number)) {
                        static_cast<void>(updateColorRule(config.colorRules, original.number, rule));
                        migrated[slot] = original.number;
                        claimed.insert(original.number);
                    } else {
                        migrated[slot] = addColorRule(config.colorRules, config.nextColorRuleNumber, rule);
                    }
                    break;
                }
            }
            for (int slot = 0; slot < 2; ++slot) {
                for (auto& rule : config.colorRules) {
                    if (migrated[slot] && rule.number == migrated[slot]) {
                        rule.jumpToRule = migrated[1 - slot];
                        // An empty legacy destination waited without executing another rule.
                        if (rule.postTriggerAction == PostTriggerAction::Jump && !rule.jumpToRule) {
                            rule.postTriggerAction = PostTriggerAction::ReverseWait;
                        }
                    }
                }
            }
            replica.colorLogicSlotRule[0] = replica.colorLogicSlotRule[1] = 0;
            replica.colorLogicEnabled = false;
        }
    };
    migrate(config.replicas);
    for (auto& preset : config.presets) { migrate(preset.replicas); }
}
