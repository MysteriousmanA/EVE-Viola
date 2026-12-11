#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"

#include <QStatusBar>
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
    connect(regionPresetController_, &RegionPresetController::presetEdited,
        this, &MainWindow::applyPresetEdit);
    connect(regionPresetController_, &RegionPresetController::presetRenamed, this,
        [this](const QString& id, const QString& name) {
            auto dormant = replicaController_.takeDormantMatching([&](const ReplicaConfig& state) {
                return state.regionPresetId == id;
            });
            for (auto& state : dormant) {
                state.regionPresetName = name;
                replicaController_.appendDormant(state);
            }
        });
    connect(regionPresetController_, &RegionPresetController::persistRequested, this, &MainWindow::persistConfiguration);
    connect(regionPresetController_, &RegionPresetController::replicaPersistRequested, this, &MainWindow::schedulePersistReplicas);
    connect(regionPresetController_, &RegionPresetController::statusMessage, this, [this](const QString& message, int timeout) { statusBar()->showMessage(message, timeout); });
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

void MainWindow::applyPresetEdit(const RegionPreset& preset, const QRect& previousMonitor, RegionPresetEdit edit)
{
    const bool applyInterval = edit != RegionPresetEdit::Regions;
    const bool moveMonitor = edit == RegionPresetEdit::Replace || previousMonitor != preset.region;
    if (!applyInterval) {
        // A display-only edit must preserve custom selections and live samples.
        regionPresetPage_->setPresets(config_.regionPresets);
        for (auto* window : registry().windows()) { window->setRegionPresets(config_.regionPresets); }
        for (auto* row : registry().rows()) { row->updateRegionPreset(preset); }
    }
    if (!moveMonitor && !applyInterval) {
        colorLogic_->refreshReplicaPresetSettings(false);
        return;
    }

    const auto bindings = boundRegionPresetIds(config_.logicBindings, config_.regionPresets);
    const auto followsPreset = [&](const ReplicaConfig& state, const QHash<QString, QString>& bound) {
        if (state.customRegion) { return false; }
        // A logic window can have a separately fine-tuned monitor. Keep that override.
        if (bound.contains(state.id) && state.capturedRegion != previousMonitor) { return false; }
        return bound.value(state.id, state.regionPresetId) == preset.id
            && (state.regionPresetId == preset.id
                || (state.regionPresetId.isEmpty() && state.capturedRegion == previousMonitor));
    };
    const auto updateSaved = [&](ReplicaConfig& state) {
        if (moveMonitor) {
            state.capturedRegion = preset.region;
            state.regionPresetId = preset.id;
            state.regionPresetName = preset.name;
        }
        if (applyInterval) { state.statisticsIntervalMs = preset.statisticsIntervalMs; }
    };
    for (auto& slot : config_.presets) {
        const auto bound = slot.logicBindings
            ? boundRegionPresetIds(*slot.logicBindings, config_.regionPresets) : bindings;
        for (auto& state : slot.replicas) {
            if (followsPreset(state, bound)) { updateSaved(state); }
        }
    }
    auto dormant = replicaController_.takeDormantMatching(
        [&](const ReplicaConfig& state) { return followsPreset(state, bindings); });
    for (auto& state : dormant) {
        updateSaved(state);
        replicaController_.appendDormant(state);
    }
    for (const auto id : replicaController_.ids()) {
        auto* window = registry().window(id);
        if (!window || !followsPreset(replicaController_.desiredConfig(id), bindings)) { continue; }
        if (moveMonitor) {
            auto updated = preset;
            if (!applyInterval) { updated.statisticsIntervalMs = window->statisticsIntervalMs(); }
            window->applyRegionPreset(updated);
        } else if (applyInterval) {
            window->setStatisticsInterval(preset.statisticsIntervalMs);
        }
    }
    if (applyInterval) { refreshRegionPresets(); }
    else { colorLogic_->refreshReplicaPresetSettings(false); }
}

void MainWindow::saveRegionPresetFromReplica(ReplicaId id)
{
    const auto window = registry().window(id);
    if (window == nullptr || !window->capturedRegion().has_value()) {
        return;
    }
    regionPresetController_->saveRegionPreset(*window->capturedRegion(), window->statisticsIntervalMs(),
                                             window->displayMargins());
}

void MainWindow::refreshRegionPresets()
{
    regionPresetPage_->setPresets(config_.regionPresets);
    for (auto* window : registry().windows()) {
        window->setRegionPresets(config_.regionPresets);
    }
    for (auto* row : registry().rows()) {
        row->setRegionPresets(config_.regionPresets);
        replicaController_.update(row->replicaId(), [row](ReplicaConfig& state) {
            row->writeRegionPreset(state);
        });
    }
    refreshReplicaFilters();
    refreshReplicaGroups();
    colorLogic_->refreshWindows();
}
