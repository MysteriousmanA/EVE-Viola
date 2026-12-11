#include "ui/color_logic_coordinator.h"

#include <utility>

#include "features/color_rule/color_logic_window_index.h"
#include "features/color_rule/logic_binding_plan.h"
#include "features/replica/replica_controller.h"
#include "runtime/window_color_logic_runtime.h"
#include "ui/pages/color_rule/color_rule_controller.h"
#include "ui/pages/color_rule/color_rule_page.h"
#include "ui/pages/color_rule/color_tolerance_dialog.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

ColorLogicCoordinator::ColorLogicCoordinator(Settings config, WindowCatalog& catalog,
    ReplicaController& replicas, ReplicaRestoreCoordinator& restore,
    const QHash<ReplicaId, ReplicaWindow*>& windows, const QHash<ReplicaId, ReplicaRow*>& rows,
    WindowColorLogicRuntime& runtime, QObject* parent)
    : QObject(parent)
    , config_(config)
    , catalog_(catalog)
    , replicas_(replicas)
    , restore_(restore)
    , windows_(windows)
    , rows_(rows)
    , runtime_(runtime)
    , bindings_(runtime, this)
{
}

void ColorLogicCoordinator::stop()
{
    bindings_.stop();
    runtime_.stop();
    stopped_ = true;
}

QList<ReplicaConfig> ColorLogicCoordinator::regionTemplates() const
{
    return logicRegionTemplates(config_.regionPresets, config_.colorTolerances);
}

QWidget* ColorLogicCoordinator::buildRulePage(QWidget* host)
{
    auto* page = new ColorRulePage;
    const auto render = [this, page] {
        page->setReplicas(regionTemplates(), logicRegionPresetNames(config_.regionPresets));
        page->setRules(config_.colorRules);
    };
    connect(this, &ColorLogicCoordinator::ruleViewChanged, page, render);
    connect(page, &ColorRulePage::colorTolerancesRequested, this, [this, host] {
        if (!editColorTolerances(host, config_.colorTolerances, config_.regionPresets)) { return; }
        refreshWindows();
        emit persistRequested();
    });
    auto* controller = new ColorRuleController(config_.colorRules, config_.nextColorRuleNumber,
        config_.regionPresets, config_.colorTolerances, host);
    controller->setParent(page);
    connect(controller, &ColorRuleController::rulesChanged, this, &ColorLogicCoordinator::refreshRules);
    connect(controller, &ColorRuleController::persistRequested, this, &ColorLogicCoordinator::persistRequested);
    connect(page, &ColorRulePage::addRequested, controller, &ColorRuleController::createColorRule);
    connect(page, &ColorRulePage::editRequested, controller, &ColorRuleController::editColorRuleNumber);
    connect(page, &ColorRulePage::deleteRequested, controller, &ColorRuleController::deleteColorRuleNumber);
    render();
    return page;
}

void ColorLogicCoordinator::refreshRules()
{
    emit rulesChanged(config_.colorRules);
    for (auto* window : windows_) {
        window->setColorRules(config_.colorRules);
    }
    refreshWindows();
}

void ColorLogicCoordinator::refreshReplicaPresetSettings(bool updateColors)
{
    const auto boundPresets = boundPresetNamesByWindow(
        config_.logicBindings, logicRegionPresetNames(config_.regionPresets));
    QHash<QString, QMargins> margins;
    for (const auto& preset : std::as_const(config_.regionPresets)) {
        margins.insert(preset.name, preset.displayMargins);
    }
    for (auto it = windows_.cbegin(); it != windows_.cend(); ++it) {
        if (!it.value()) { continue; }
        const auto saved = replicas_.desiredConfig(it.key());
        auto* row = rows_.value(it.key());
        const auto name = boundPresets.value(saved.id, row ? row->currentRegionPresetName() : QString{});
        it.value()->setDisplayMargins(margins.value(name));
        if (updateColors) {
            it.value()->setStatisticsColors(regionColorTolerances(config_.regionPresets, config_.colorTolerances, name));
        }
    }
}

void ColorLogicCoordinator::refreshWindows()
{
    refreshReplicaTargets();
    refreshBindings();
}

void ColorLogicCoordinator::refreshReplicaTargets()
{
    emit ruleViewChanged();
    refreshReplicaPresetSettings(true);
    const auto ruleReferences = colorLogicReferencesByWindow(config_.colorRules);
    for (auto it = windows_.cbegin(); it != windows_.cend(); ++it) {
        const auto config = replicas_.desiredConfig(it.key());
        runtime_.attach(config.id, it.value()->colorLogicTarget());
        if (auto row = rows_.value(it.key())) {
            QStringList references;
            for (const auto& reference : ruleReferences.value(config.id)) {
                references.append(QStringLiteral("#%1 %2").arg(reference.number).arg(reference.note));
            }
            row->setColorLogicSummary(references.isEmpty() ? QStringLiteral("未被图色逻辑引用")
                : QStringLiteral("关联图色逻辑：%1").arg(references.join(QStringLiteral("、"))));
        }
    }
}
