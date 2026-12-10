#include "ui/pages/color_rule/color_rule_controller.h"
#include "features/color_rule/color_rule_config.h"
#include "features/color_rule/logic_binding_plan.h"
#include "ui/pages/color_rule/color_rule_dialog.h"
#include <QMessageBox>
#include <utility>

ColorRuleController::ColorRuleController(QList<ColorRule>& rules, int& nextNumber,
    const QList<RegionPreset>& presets, const QList<PixelColorTarget>& defaults, QWidget* host)
    : QObject(host), rules_(rules), nextNumber_(nextNumber), presets_(presets), defaults_(defaults), host_(host)
{
}
void ColorRuleController::createColorRule()
{
    const auto rule = promptColorRule(host_, {}, logicRegionTemplates(presets_, defaults_),
        rules_, logicRegionPresetNames(presets_));
    if (!rule.has_value()) {
        return;
    }
    static_cast<void>(addColorRule(rules_, nextNumber_, *rule));
    emit rulesChanged();
    emit persistRequested();
}
void ColorRuleController::editColorRuleNumber(int number)
{
    for (const auto &current : std::as_const(rules_)) {
        if (current.number == number) {
            const auto edited = promptColorRule(host_, current, logicRegionTemplates(presets_, defaults_),
                rules_, logicRegionPresetNames(presets_));
            if (edited.has_value() && updateColorRule(rules_, number, *edited)) {
                emit rulesChanged();
                emit persistRequested();
            }
            return;
        }
    }
}
void ColorRuleController::deleteColorRuleNumber(int number)
{
    if (QMessageBox::question(host_, QStringLiteral("删除图色规则"),
                              QStringLiteral("确定删除规则 #%1？").arg(number)) !=
        QMessageBox::Yes) {
        return;
    }
    if (removeColorRule(rules_, number)) {
        emit rulesChanged();
        emit persistRequested();
    }
}
