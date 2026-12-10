#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"

#include <QStatusBar>
#include "features/color_rule/color_logic_window_index.h"
#include "features/color_rule/logic_binding_plan.h"
#include "features/region_preset/region_preset_config.h"
#include "ui/pages/region_preset/region_preset_page.h"
#include "ui/pages/region_preset/region_preset_controller.h"
#include "ui/region_capture_controller.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

QWidget* MainWindow::buildRegionPresetPage()
{
    regionPresetPage_ = new RegionPresetPage;
    regionPresetController_ = new RegionPresetController(config_.regionPresets,
        [this](int row, const QString& name) { return renameRegionPreset(config_, row, name); }, this);
    connect(regionPresetController_, &RegionPresetController::presetsChanged, this, &MainWindow::refreshRegionPresets);
    connect(regionPresetPage_, &RegionPresetPage::previewRequested, this,
        [this](const RegionPreset& preset) {
            regionCaptureController_->beginDisplayPreview(preset, *statisticsCoordinator_);
        });
    connect(regionCaptureController_, &RegionCaptureController::regionsAccepted,
        regionPresetController_, &RegionPresetController::updateRegions);
    connect(regionPresetController_, &RegionPresetController::regionsChanged,
        this, &MainWindow::updatePresetRegions);
    connect(regionPresetController_, &RegionPresetController::presetRenamed, this,
        [this](const QString& previousName, const QString& name) {
            for (auto* row : rows_) {
                if (row->currentRegionPresetName() != previousName) { continue; }
                row->setRegionPresets(config_.regionPresets);
                row->setCurrentRegionPresetName(name);
                replicaController_.update(row->replicaId(), [&](ReplicaConfig& state) {
                    state.regionPresetName = name;
                });
            }
            auto dormant = replicaController_.takeDormantMatching([&](const ReplicaConfig& state) {
                return state.regionPresetName == previousName;
            });
            for (auto& state : dormant) {
                state.regionPresetName = name;
                replicaController_.appendDormant(state);
            }
        });
    connect(regionPresetController_, &RegionPresetController::persistRequested, this, &MainWindow::persistConfiguration);
    connect(regionPresetController_, &RegionPresetController::replicaPersistRequested, this, &MainWindow::schedulePersistReplicas);
    connect(regionPresetController_, &RegionPresetController::statusMessage, this, [this](const QString& message, int timeout) { statusBar()->showMessage(message, timeout); });
    connect(regionPresetController_, &RegionPresetController::presetReplaced, this,
        [this](const QString& previousName, const RegionPreset& preset) {
            for (auto row = rows_.cbegin(); row != rows_.cend(); ++row) {
                if (row.value() && row.value()->currentRegionPresetName().compare(previousName, Qt::CaseInsensitive) == 0) {
                    if (auto* replica = windows_.value(row.key())) {
                        replica->applyRegionPreset(preset);
                        row.value()->setCurrentRegionPresetName(preset.name);
                    }
                }
            }
        });
    connect(regionPresetController_, &RegionPresetController::intervalChanged, this,
        [this](const QString& name, int interval) {
            for (auto row = rows_.cbegin(); row != rows_.cend(); ++row) {
                if (row.value() && row.value()->currentRegionPresetName().compare(name, Qt::CaseInsensitive) == 0) {
                    if (auto* replica = windows_.value(row.key())) { replica->setStatisticsInterval(interval); }
                }
            }
        });
    connect(
        regionPresetPage_, &RegionPresetPage::renameRequested,
        regionPresetController_, &RegionPresetController::renameRegionPresetAt);
    connect(
        regionPresetPage_, &RegionPresetPage::deleteRequested,
        regionPresetController_, &RegionPresetController::deleteRegionPresetAt);
    connect(
        regionPresetPage_, &RegionPresetPage::statisticsIntervalChanged,
        regionPresetController_, &RegionPresetController::updateRegionPresetInterval);
    return regionPresetPage_;
}

void MainWindow::updatePresetRegions(const RegionPreset& preset, const QRect& previousMonitor)
{
    regionPresetPage_->setPresets(config_.regionPresets);
    for (auto* window : windows_) { window->setRegionPresets(config_.regionPresets); }
    for (auto* row : rows_) { row->updateRegionPreset(preset); }
    if (previousMonitor == preset.region) {
        colorLogic_->refreshReplicaPresetSettings(false);
        return;
    }

    const auto names = logicRegionPresetNames(config_.regionPresets);
    const auto bindings = boundPresetNamesByWindow(config_.logicBindings, names);
    const auto followsPreset = [&](const ReplicaConfig& state, const QHash<QString, QString>& bound) {
        // A logic window can have a separately fine-tuned monitor. Keep that override.
        return bound.value(state.id, state.regionPresetName) == preset.name
            && (state.regionPresetName == preset.name || state.capturedRegion == previousMonitor);
    };
    for (auto& slot : config_.presets) {
        const auto bound = slot.logicBindings ? boundPresetNamesByWindow(*slot.logicBindings, names) : bindings;
        for (auto& state : slot.replicas) {
            if (followsPreset(state, bound)) { state.capturedRegion = preset.region; }
        }
    }
    auto dormant = replicaController_.takeDormantMatching(
        [&](const ReplicaConfig& state) { return followsPreset(state, bindings); });
    for (auto& state : dormant) {
        state.capturedRegion = preset.region;
        replicaController_.appendDormant(state);
    }
    for (const auto id : replicaController_.ids()) {
        auto* window = windows_.value(id);
        if (!window || !followsPreset(replicaController_.desiredConfig(id), bindings)) { continue; }
        auto updated = preset;
        updated.statisticsIntervalMs = window->statisticsIntervalMs();
        window->applyRegionPreset(updated);
    }
    colorLogic_->refreshReplicaPresetSettings(false);
}

void MainWindow::saveRegionPresetFromReplica(ReplicaId id)
{
    const auto window = windows_.value(id);
    if (window == nullptr || !window->capturedRegion().has_value()) {
        return;
    }
    regionPresetController_->saveRegionPreset(*window->capturedRegion(), window->statisticsIntervalMs(),
                                             window->displayMargins());
}

void MainWindow::refreshRegionPresets()
{
    regionPresetPage_->setPresets(config_.regionPresets);
    for (auto* window : windows_) {
        window->setRegionPresets(config_.regionPresets);
    }
    for (auto* row : rows_) {
        row->setRegionPresets(config_.regionPresets);
    }
    refreshReplicaFilters();
    refreshReplicaGroups();
    colorLogic_->refreshWindows();
}
