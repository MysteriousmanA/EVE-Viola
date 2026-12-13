#include "config/config_schema.h"

#include "config/config_types.h"
#include "config/json_document_io.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QSet>

#include <initializer_list>
#include <limits>

namespace ConfigDocumentIO {
namespace {

// Check the JSON before Qt's converting accessors can turn an unexpected type
// into a default. Keep optional fields optional and leave reference resolution,
// action names and preference normalization to their existing readers.
struct Field {
    QJsonValue value;
    QString path;
    QString* error;

    Field operator[](const QString& key) const
    {
        return {value.toObject().value(key), path + QLatin1Char('.') + key, error};
    }

    bool invalid(const QString& reason) const
    {
        return fail(error, QStringLiteral("配置字段无效 %1，%2").arg(path, reason));
    }

    bool nonempty() const
    {
        return !value.toString().trimmed().isEmpty() || invalid(QStringLiteral("需要非空字符串"));
    }

    bool positive() const
    {
        return value.toInt() > 0 || invalid(QStringLiteral("需要正整数"));
    }

    bool uniqueId(QSet<QString>& seen) const
    {
        const auto id = value.toString();
        if (id.isEmpty() || id != id.trimmed() || seen.contains(id)) {
            return invalid(QStringLiteral("标识为空、格式无效或重复"));
        }
        seen.insert(id);
        return true;
    }

    // All numeric fields in these sections are read with QJsonValue::toInt().
    static bool integer(const QJsonValue& v)
    {
        return v.isDouble() && v.toDouble() == v.toInt();
    }

    bool optional(QJsonValue::Type type, std::initializer_list<const char*> keys) const
    {
        const auto object = value.toObject();
        for (const auto* key : keys) {
            const auto v = object.value(QLatin1StringView(key));
            if (v.isUndefined()) { continue; }
            if (type == QJsonValue::Double ? integer(v) : v.type() == type) { continue; }
            const auto field = (*this)[QString::fromLatin1(key)];
            if (type == QJsonValue::Double) { return field.invalid(QStringLiteral("需要整数")); }
            if (type == QJsonValue::Bool) { return field.invalid(QStringLiteral("需要布尔值")); }
            return field.invalid(QStringLiteral("需要字符串"));
        }
        return true;
    }

    template<typename Check>
    bool object(Check check) const
    {
        if (value.isUndefined()) { return true; }
        return value.isObject() ? check(*this) : invalid(QStringLiteral("需要对象"));
    }

    template<typename Check>
    bool each(Check check, bool required = false) const
    {
        if (!required && value.isUndefined()) { return true; }
        if (!value.isArray()) { return invalid(QStringLiteral("需要数组")); }
        const auto array = value.toArray();
        for (qsizetype i = 0; i < array.size(); ++i) {
            const Field item{array.at(i), path + QStringLiteral("[%1]").arg(i), error};
            if (!check(item)) { return false; }
        }
        return true;
    }

    template<typename Check>
    bool objects(Check check, bool required = false) const
    {
        return each([&](const Field& item) { return item.object(check); }, required);
    }

    bool strings() const
    {
        return each([](const Field& item) {
            return item.value.isString() || item.invalid(QStringLiteral("需要字符串"));
        });
    }
};

constexpr auto text = QJsonValue::String;
constexpr auto flag = QJsonValue::Bool;
constexpr auto number = QJsonValue::Double;

bool colorTarget(const Field& target)
{
    const auto color = target["color"];
    return (pixelColorValue(color.value.toString()).isValid() || color.invalid(QStringLiteral("颜色无效")))
        && target.optional(number, {"tolerance"});
}

bool rectangle(const Field& rect)
{
    return rect.optional(number, {"x", "y"}) && rect["width"].positive() && rect["height"].positive();
}

bool regions(const Field& list)
{
    QSet<QString> ids;
    return list.objects([&](const Field& region) {
        return region["id"].uniqueId(ids) && region["name"].nonempty() && rectangle(region)
            && region.optional(number, {"statisticsIntervalMs"})
            && region["colorTolerances"].objects(colorTarget)
            && region["displayMargins"].object([](const Field& margins) {
                return margins.optional(number, {"left", "top", "right", "bottom"});
            });
    }, true);
}

bool condition(const Field& item)
{
    // Empty objects are the serialized form of unused conditions.
    return item.optional(text, {"pixel", "expression", "replicaId"})
        && item.optional(number, {"tolerance"});
}

bool rules(const Field& list)
{
    QSet<int> numbers;
    return list.objects([&](const Field& rule) {
        const auto id = rule["number"];
        const int n = id.value.toInt();
        if (!id.positive()) { return false; }
        if (n == std::numeric_limits<int>::max() || numbers.contains(n)) {
            return id.invalid(QStringLiteral("规则编号重复或过大"));
        }
        numbers.insert(n);
        return rule.optional(flag, {"enabled"})
            && rule.optional(number, {"jumpToRule", "triggerLimitSeconds", "triggerLimitCount"})
            && rule.optional(text, {"targetReplicaId", "note", "triggerConditionRelation",
                                    "triggerFeedbackType", "triggerFeedbackAudio", "postTriggerAction",
                                    "triggerFeedback", "conditionLimit", "triggerPixel", "triggerCondition"})
            && rule["triggerCondition1"].object(condition)
            && rule["triggerCondition2"].object(condition)
            && rule["windowConditions"].objects(condition)
            && rule["windowSwitches"].objects([](const Field& item) {
                return item["replicaId"].nonempty() && item.optional(text, {"borderColor"})
                    && item.optional(number, {"middleClickRule"});
            });
    }, true);
}

bool bindings(const Field& list)
{
    QSet<QString> ids;
    return list.objects([&](const Field& binding) {
        return binding["id"].uniqueId(ids) && binding["ruleNumber"].positive()
            && binding.optional(text, {"sourceTitle", "sourceProcessName"})
            && binding.optional(flag, {"enabled"})
            && binding["windowIds"].object([](const Field& map) {
                const auto values = map.value.toObject();
                for (auto it = values.begin(); it != values.end(); ++it) {
                    if (it.key().trimmed().isEmpty()) { return map.invalid(QStringLiteral("窗口映射键为空")); }
                    if (!map[it.key()].nonempty()) { return false; }
                }
                return true;
            });
    });
}

bool replicas(const Field& list)
{
    QSet<QString> ids;
    return list.objects([&](const Field& replica) {
        const auto slotsField = replica["colorLogicSlotRules"];
        if (slotsField.value.toArray().size() > 2) {
            return slotsField.invalid(QStringLiteral("最多允许两个规则槽位"));
        }
        return replica["id"].uniqueId(ids)
            && replica.optional(text, {"sourceTitle", "regionPresetName", "regionPresetId", "slotColor1", "slotColor2"})
            && replica.optional(flag, {"customRegion", "colorLogicEnabled", "visible", "collapsed"})
            && replica.optional(number, {"statisticsIntervalMs", "activeColorLogicSlot", "positionX", "positionY"})
            && (replica["width"].value.isUndefined() || replica["width"].positive())
            && (replica["height"].value.isUndefined() || replica["height"].positive())
            && replica["capturedRegion"].object([](const Field& rect) {
                return rect.value.toObject().isEmpty() || rectangle(rect);
            })
            && replica["statisticsColors"].objects(colorTarget)
            && slotsField.each([](const Field& slot) {
                return Field::integer(slot.value) || slot.invalid(QStringLiteral("需要整数规则编号"));
            });
    }, true);
}

bool shortcut(const Field& item)
{
    if (!item["key"].nonempty() || !item.optional(flag, {"requireTriggered"})) { return false; }
    const auto modifiers = item["modifiers"];
    if (!Field::integer(modifiers.value)) { return modifiers.invalid(QStringLiteral("需要整数修饰键")); }
    const auto from = item["fromRule"];
    const auto to = item["toRule"];
    if (from.value.isUndefined() && to.value.isUndefined()) { return item["ruleNumber"].positive(); }
    return (Field::integer(from.value) || from.invalid(QStringLiteral("需要整数规则编号")))
        && (Field::integer(to.value) || to.invalid(QStringLiteral("需要整数规则编号")));
}

bool options(const Field& root)
{
    const auto account = [](const Field& item) {
        return item["windowTitle"].nonempty() && item.optional(text, {"nickname"});
    };
    return root.optional(flag, {"restoreWindowsWithGame", "keepInTray", "useGraphicsCapture",
                                "raiseReplicaOnClick", "lockReplicaSize", "activateSourceOnColorLogicTrigger"})
        && root.optional(number, {"defaultPresetSlot", "automaticActivationCooldownMs",
                                  "automaticActivationMouseQuietPeriodMs", "triggerSwitchRecentSeconds",
                                  "radialSwitchRecentSeconds", "activeCycleGroup"})
        && root.optional(text, {"theme", "triggerSwitchKey", "radialSwitchKey", "previousClientKey", "nextClientKey"})
        && root["lockedReplicaSizeIds"].strings()
        && root["previousClientKeys"].strings() && root["nextClientKeys"].strings()
        && root["logicShortcuts"].objects(shortcut)
        && root["accounts"].objects(account) && root["radialAccounts"].objects(account)
        && root["cycleGroups"].objects([](const Field& group) {
            return group.optional(text, {"name"}) && group.optional(flag, {"customOrder"})
                && group["members"].strings();
        });
}

bool point(const Field& field)
{
    if (field.value.toArray().size() != 2) { return field.invalid(QStringLiteral("需要两个坐标")); }
    return field.each([](const Field& coordinate) {
        return Field::integer(coordinate.value) || coordinate.invalid(QStringLiteral("需要整数坐标"));
    });
}

bool partition(const Field& root)
{
    QSet<QString> ids;
    return root.optional(number, {"version", "defaultWidth"})
        && root.optional(text, {"defaultColor", "selectedColor"})
        && root.optional(flag, {"visible", "onlyShowWhenEveDetected"})
        && root["lines"].objects([&](const Field& line) {
            const auto start = line["start"];
            const auto end = line["end"];
            if (!line["id"].uniqueId(ids) || !point(start) || !point(end)
                || !line.optional(text, {"type", "color", "note"}) || !line.optional(number, {"width"})) {
                return false;
            }
            const auto a = start.value.toArray();
            const auto b = end.value.toArray();
            const auto type = line["type"].value.toString();
            const bool horizontal = a.at(1) == b.at(1) && a.at(0) != b.at(0);
            const bool vertical = a.at(0) == b.at(0) && a.at(1) != b.at(1);
            if (!horizontal && !vertical) { return end.invalid(QStringLiteral("分区线须水平或垂直且长度大于零")); }
            return type.isEmpty() || type == (horizontal ? "horizontal" : "vertical")
                || line["type"].invalid(QStringLiteral("方向与端点不符"));
        }, true);
}

bool preset(const Field& root)
{
    const auto configured = root["hasConfig"];
    if (!configured.value.isBool()) { return configured.invalid(QStringLiteral("需要布尔值")); }
    // Embedded global sections can still be read as a fallback by JsonConfigStore.
    return root.optional(text, {"name"}) && replicas(root["replicas"]) && bindings(root["logicBindings"])
        && (root["regionPresets"].value.isUndefined() || regions(root["regionPresets"]))
        && (root["colorRules"].value.isUndefined() || rules(root["colorRules"]))
        && root.optional(number, {"nextColorRuleNumber"});
}

} // namespace

bool validateSchema(const QJsonObject& object, const QString& name, QString* error)
{
    const auto version = object.value(QStringLiteral("schemaVersion"));
    // Legacy files rely on partial sections, generated IDs and tolerant migration.
    if (version.isUndefined() || version.toInt() == 1) { return true; }
    if (version.toInt() != currentSchemaVersion) {
        return fail(error, QStringLiteral("配置文件 %1 的 schemaVersion 无效或当前程序不支持，请检查文件或使用兼容版本。").arg(name));
    }

    const Field root{object, name, error};
    const auto file = QFileInfo(name).fileName();
    if (file == QStringLiteral("regionPresets.json")) {
        return regions(root["regionPresets"]) && root["colorTolerances"].objects(colorTarget);
    }
    if (file == QStringLiteral("colorRules.json")) {
        const auto next = root["nextColorRuleNumber"];
        return rules(root["colorRules"]) && bindings(root["logicBindings"])
            && (next.value.isUndefined() || next.positive());
    }
    if (file == QStringLiteral("replicas.json")) { return replicas(root["replicas"]) && options(root); }
    if (file == QStringLiteral("pagePartition.json")) { return partition(root); }
    for (int i = 1; i <= kPresetCount; ++i) {
        if (file == QStringLiteral("preset%1.json").arg(i)) { return preset(root); }
    }
    return fail(error, QStringLiteral("未知配置文件 %1").arg(name));
}

} // namespace ConfigDocumentIO
