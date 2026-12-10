#pragma once

#include "config/config_types.h"
#include <QStringList>
#include <optional>

template<typename Value>
struct ColorRuleOption {
    Value value;
    QString id;
    QString label;
    QStringList legacyNames;
    QString description;
};

[[nodiscard]] const QList<ColorRuleOption<TriggerFeedback>>& triggerFeedbackOptions();
[[nodiscard]] const QList<ColorRuleOption<PostTriggerAction>>& postTriggerActionOptions();

[[nodiscard]] QString triggerFeedbackName(TriggerFeedback feedback);
[[nodiscard]] QString triggerFeedbackId(TriggerFeedback feedback);
[[nodiscard]] std::optional<TriggerFeedback> triggerFeedbackFromName(const QString& name);
[[nodiscard]] QString postTriggerActionName(PostTriggerAction action);
[[nodiscard]] QString postTriggerActionHelp(PostTriggerAction action);
[[nodiscard]] QString postTriggerActionId(PostTriggerAction action);
[[nodiscard]] std::optional<PostTriggerAction> postTriggerActionFromName(const QString& name);
