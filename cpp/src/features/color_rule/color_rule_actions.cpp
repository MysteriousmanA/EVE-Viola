#include "features/color_rule/color_rule_actions.h"

// Keep historical JSON names independent of editable labels. Table order is editor order.
const QList<ColorRuleOption<TriggerFeedback>>& triggerFeedbackOptions()
{
    static const QList<ColorRuleOption<TriggerFeedback>> options{
        {TriggerFeedback::None, QStringLiteral("none"), QStringLiteral("无"),
         {QStringLiteral("无")}, {}},
        {TriggerFeedback::Popup, QStringLiteral("popup"), QStringLiteral("弹窗"),
         {QStringLiteral("弹窗")}, {}},
        {TriggerFeedback::Audio, QStringLiteral("audio"), QStringLiteral("播放音频"),
         {QStringLiteral("播放音频")}, {}},
    };
    return options;
}

const QList<ColorRuleOption<PostTriggerAction>>& postTriggerActionOptions()
{
    static const QList<ColorRuleOption<PostTriggerAction>> options{
        {PostTriggerAction::Loop, QStringLiteral("loop"), QStringLiteral("正向循环"),
         {QStringLiteral("正向循环"), QStringLiteral("恢复原状态")},
         QStringLiteral("条件持续满足时，在完成反馈后继续检测并触发。")},
        {PostTriggerAction::ReverseWait, QStringLiteral("reverse_wait"), QStringLiteral("反向等待"),
         {QStringLiteral("反向等待")},
         QStringLiteral("本次反馈完成后停止闪烁，恢复常驻边框色；等待条件解除，再满足时重新触发。")},
        {PostTriggerAction::Jump, QStringLiteral("jump"), QStringLiteral("切换至另一状态"),
         {QStringLiteral("切换至另一状态"), QStringLiteral("跳转至另一状态"), QStringLiteral("跳转至状态")},
         QStringLiteral("触发并完成反馈后，停用当前逻辑，启用关联的图色逻辑。")},
    };
    return options;
}

namespace {
template<typename Value>
const ColorRuleOption<Value>& optionFor(const QList<ColorRuleOption<Value>>& options, Value value)
{
    for (const auto& option : options) {
        if (option.value == value) { return option; }
    }
    static const ColorRuleOption<Value> unknown{};
    return unknown;
}

template<typename Value>
std::optional<Value> parseOption(const QList<ColorRuleOption<Value>>& options, const QString& name)
{
    for (const auto& option : options) {
        if (option.id.compare(name, Qt::CaseInsensitive) == 0
            || option.legacyNames.contains(name, Qt::CaseInsensitive)) {
            return option.value;
        }
    }
    return std::nullopt;
}
}

QString triggerFeedbackName(TriggerFeedback feedback)
{
    return optionFor(triggerFeedbackOptions(), feedback).label;
}

QString triggerFeedbackId(TriggerFeedback feedback)
{
    return optionFor(triggerFeedbackOptions(), feedback).id;
}

std::optional<TriggerFeedback> triggerFeedbackFromName(const QString& name)
{
    return parseOption(triggerFeedbackOptions(), name);
}

QString postTriggerActionName(PostTriggerAction action)
{
    return optionFor(postTriggerActionOptions(), action).label;
}

QString postTriggerActionHelp(PostTriggerAction action)
{
    const auto& option = optionFor(postTriggerActionOptions(), action);
    return option.description.isEmpty() ? QString{}
        : QStringLiteral("%1：%2").arg(option.label, option.description);
}

QString postTriggerActionId(PostTriggerAction action)
{
    return optionFor(postTriggerActionOptions(), action).id;
}

std::optional<PostTriggerAction> postTriggerActionFromName(const QString& name)
{
    return parseOption(postTriggerActionOptions(), name);
}
