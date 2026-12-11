#include "ui/color_logic_coordinator.h"

#include <utility>

#include <QHash>

#include "features/color_rule/color_logic_window_index.h"
#include "features/color_rule/logic_binding_plan.h"
#include "features/replica/replica_controller.h"
#include "runtime/window_color_logic_runtime.h"
#include "ui/pages/color_rule/color_rule_controller.h"
#include "ui/pages/color_rule/color_rule_page.h"
#include "ui/pages/color_rule/color_tolerance_dialog.h"
#include "ui/replica_registry.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

ColorLogicCoordinator::ColorLogicCoordinator(Settings config, WindowCatalog& catalog,
    ReplicaController& replicas, ReplicaRestoreCoordinator& restore,
    const ReplicaRegistry& registry, WindowColorLogicRuntime& runtime, QObject* parent)
    : QObject(parent)
    , config_(config)
    , catalog_(catalog)
    , replicas_(replicas)
    , restore_(restore)
    , registry_(registry)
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
    for (auto* window : registry_.windows()) {
        window->setColorRules(config_.colorRules);
    }
    refreshWindows();
}

QHash<QString, QString> boundRegionPresetIds(
    const QList<LogicBindingConfig>& bindings, const QList<RegionPreset>& presets)
{
    QHash<QString, QString> ids;
    for (const auto& preset : presets) {
        ids.insert(logicRegionPresetId(preset), preset.id);
    }
    return boundPresetNamesByWindow(bindings, ids);
}

void ColorLogicCoordinator::refreshReplicaPresetSettings(bool updateColors)
{
    const auto boundPresets = boundRegionPresetIds(config_.logicBindings, config_.regionPresets);
    QHash<QString, RegionPreset> presets;
    for (const auto& preset : std::as_const(config_.regionPresets)) {
        presets.insert(preset.id, preset);
    }
    for (auto* window : registry_.windows()) {
        const auto id = window->replicaId();
        const auto saved = replicas_.desiredConfig(id);
        // Restore sets the desired ID before capture signals can infer a different
        // preset with the same rectangle. Only an unassigned row needs that inference.
        auto selectedId = saved.regionPresetId;
        if (!saved.customRegion && selectedId.isEmpty()) {
            if (const auto* row = registry_.row(id)) { selectedId = row->currentRegionPresetId(); }
        }
        const auto presetId = boundPresets.value(saved.id, selectedId);
        const auto preset = presets.constFind(presetId);
        window->setDisplayMargins(preset == presets.cend() ? QMargins{} : preset->displayMargins);
        // Removing a binding can leave its colors on a custom row until the next full refresh.
        if (updateColors || (saved.customRegion && preset == presets.cend()
                             && window->statisticsColors() != config_.colorTolerances)) {
            window->setStatisticsColors(preset == presets.cend() || preset->colorTolerances.isEmpty()
                ? config_.colorTolerances : preset->colorTolerances);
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
    if (preparingShortcut_) { return; }
    emit ruleViewChanged();
    refreshReplicaPresetSettings(true);
    const auto ruleReferences = colorLogicReferencesByWindow(config_.colorRules);
    for (auto* window : registry_.windows()) {
        const auto id = window->replicaId();
        const auto config = replicas_.desiredConfig(id);
        runtime_.attach(config.id, window->colorLogicTarget());
        if (auto* row = registry_.row(id)) {
            QStringList references;
            for (const auto& reference : ruleReferences.value(config.id)) {
                references.append(QStringLiteral("#%1 %2").arg(reference.number).arg(reference.note));
            }
            row->setColorLogicSummary(references.isEmpty() ? QStringLiteral("未被图色逻辑引用")
                : QStringLiteral("关联图色逻辑：%1").arg(references.join(QStringLiteral("、"))));
        }
    }
}
