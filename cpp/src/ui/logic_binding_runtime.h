#pragma once
#include <optional>
#include <QObject>
#include <QHash>
#include <QStringList>
#include "config/config_types.h"
#include "features/color_rule/runtime_color_rule_compiler.h"
#include "platform/window_info.h"
class ReplicaWindow;
class WindowColorLogicRuntime;
struct WindowSnapshot;

class LogicBindingRuntime final : public QObject {
    Q_OBJECT
public:
    explicit LogicBindingRuntime(WindowColorLogicRuntime& logic, QObject* parent = nullptr);
    ~LogicBindingRuntime() override;
    bool configure(const QList<ColorRule>& rules, const QList<LogicBindingConfig>& bindings,
        const QList<ReplicaConfig>& templates, const WindowSnapshot& snapshot,
        const QHash<QString, ReplicaWindow*>& replicas, bool force = false,
        const QString& requiredBinding = {});
    QHash<QString, QString> statuses() const { return statuses_; }
    QList<ReplicaWindow*> windowsForBinding(const QString& id) const;
    enum class Transition { Ignored, MissingTarget, Applied };
    [[nodiscard]] QSet<int> triggeredSources(int fromRule, quintptr source) const;
    [[nodiscard]] Transition transition(int fromRule, int toRule, quintptr source,
                                        const std::optional<QSet<int>>& allowedSources,
                                        QSet<QString>& endedBindings);
    void stop();
private:
    WindowColorLogicRuntime& logic_;
    QList<ColorRule> rules_;
    QList<LogicBindingConfig> bindings_;
    QList<ReplicaConfig> templates_;
    QHash<QString, WindowInfo> resolved_;
    bool enumerationAvailable_{};
    QHash<QString, QString> statuses_;
    QHash<QString, ReplicaWindow*> replicas_;
    QHash<QString, std::uintptr_t> checkedSources_;
    QHash<QString, QStringList> bindingWindowIds_;
    QHash<QString, QHash<int, int>> bindingRuleNumbers_;
    RuntimeColorRuleCompiler ruleCompiler_;
};
