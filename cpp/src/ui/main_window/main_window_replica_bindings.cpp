#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"

#include "runtime/replica_color_logic_target.h"
#include "ui/desktop_pet_page.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

void MainWindow::connectReplicaSignals(ReplicaWindow* window, ReplicaRow* row)
{
    connect(window, &ReplicaWindow::regionPresetApplied, row, &ReplicaRow::setCurrentRegionPresetName);
    connect(window, &ReplicaWindow::displaySourceSizeChanged, row, &ReplicaRow::setDisplaySourceSize);
    connect(row, &ReplicaRow::regionPresetNameChanged, colorLogic_.get(), &ColorLogicCoordinator::refreshWindows);
    connect(row, &ReplicaRow::regionPresetNameChanged, this, &MainWindow::schedulePersistReplicas);
    connect(
        row,
        &ReplicaRow::replicaVisibilityChanged,
        window,
        [this, window, id = window->replicaId()](bool visible) {
            replicaController_.update(id, [visible](ReplicaConfig& state) { state.visible = visible; });
            if (runtimePolicy_.replicaVisible(visible)) { window->show(); }
            else { window->hide(); }
        });
    connect(
        window,
        &ReplicaWindow::visibilityChanged,
        row,
        &ReplicaRow::setVisibilityChecked);
    const auto showPetMessage = [this, window](int ruleNumber) {
        const QString sourceTitle = window->source() ? window->source()->title : QString{};
        desktopPetPage_->showRuleMessage(ruleNumber, sourceTitle, config_.quickSwitch.accounts);
    };
    connect(window, &ReplicaWindow::colorLogicTriggered, desktopPetPage_, showPetMessage);
    connect(window, &ReplicaWindow::colorLogicNotificationRequested,
            desktopPetPage_, showPetMessage);
    connect(
        window,
        &ReplicaWindow::sourceTitleChanged,
        row,
        [window, row](const QString& title) {
            if (window->source().has_value()) {
                row->setSourceWindow(*window->source());
            } else {
                row->setSourceTitle(title);
            }
        });
    connect(
        window,
        &ReplicaWindow::sourceTitleChanged,
        this,
        [this](const QString&) {
            refreshReplicaFilters();
            refreshReplicaGroups();
            colorLogic_->refreshWindows();
        });
    connect(
        window,
        &ReplicaWindow::sourceUnavailable,
        this,
        [this, id = window->replicaId()](const QString& title) {
            auto desired = replicaController_.desiredConfig(id);
            if (!title.isEmpty()) {
                desired.sourceTitle = title;
                replicaController_.setDesiredConfig(id, desired);
            }
            if (config_.restoreWindowsWithGame) {
                replicaController_.appendDormant(replicaConfigFor(id, desired));
            }
            // Source monitoring already refreshed the shared catalog. Reuse it
            // when closing callbacks refresh or restore the other logic windows.
        });
    connect(
        window,
        &ReplicaWindow::regionCaptureChanged,
        row,
        &ReplicaRow::setCaptureRegion);
    connect(
        row,
        &ReplicaRow::regionEditRequested,
        window,
        &ReplicaWindow::setCapturedRegion);
    connect(
        row,
        &ReplicaRow::regionPresetSelected,
        window,
        [this, window, row](const RegionPreset& preset) {
            window->applyRegionPreset(preset);
            row->setCurrentRegionPresetName(preset.name);
            refreshReplicaFilters();
            refreshReplicaGroups();
            colorLogic_->refreshWindows();
        });
    connect(
        window,
        &ReplicaWindow::regionCaptured,
        row,
        &ReplicaRow::setCurrentRegion);
    connect(
        window,
        &ReplicaWindow::regionCaptureChanged,
        this,
        [this](const QString&) {
            refreshReplicaFilters();
            refreshReplicaGroups();
            colorLogic_->refreshWindows();
        });
    connect(
        window,
        &ReplicaWindow::positionChanged,
        row,
        &ReplicaRow::setWindowPosition);
    connect(
        window,
        &ReplicaWindow::positionChanged,
        this,
        [this](const QPoint&) { scheduleReplicaOverlapOrder(); });
    connect(
        window,
        &ReplicaWindow::sizeChanged,
        row,
        &ReplicaRow::setWindowSize);
    connect(
        window,
        &ReplicaWindow::sizeChanged,
        this,
        [this](const QSize&) { scheduleReplicaOverlapOrder(); });
    connect(
        row,
        &ReplicaRow::replicaVisibilityChanged,
        this,
        [this](bool) { scheduleReplicaOverlapOrder(); });
    connect(
        row,
        &ReplicaRow::positionEditRequested,
        window,
        &ReplicaWindow::moveTo);
    connect(
        row,
        &ReplicaRow::scalePercentageEdited,
        window,
        &ReplicaWindow::resizeToScalePercentage);
    connect(
        row,
        &ReplicaRow::statisticsIntervalChanged,
        window,
        &ReplicaWindow::setStatisticsInterval);
    connect(
        window,
        &ReplicaWindow::statisticsIntervalChanged,
        row,
        &ReplicaRow::setStatisticsInterval);
    connect(
        window,
        &ReplicaWindow::statisticsIntervalChanged,
        this,
        [this](int) { refreshReplicaGroups(); });
    connect(window->colorLogicTarget(), &ReplicaColorLogicTarget::activeColorsUpdated,
        row, &ReplicaRow::setStatisticsColors);
    connect(
        window,
        &ReplicaWindow::colorStatisticsChanged,
        row,
        &ReplicaRow::setColorStatistics);
    connect(
        window,
        &ReplicaWindow::pixelStatisticsUnavailable,
        row,
        &ReplicaRow::clearPixelStatistics);
    connect(
        window,
        &ReplicaWindow::flashStateChanged,
        this,
        &MainWindow::updateFlashAggregate);
    connect(
        window,
        &ReplicaWindow::positionChanged,
        this,
        &MainWindow::schedulePersistReplicas);
    connect(
        window,
        &ReplicaWindow::sizeChanged,
        this,
        &MainWindow::schedulePersistReplicas);
    connect(
        window,
        &ReplicaWindow::sourceTitleChanged,
        this,
        &MainWindow::schedulePersistReplicas);
    connect(
        window,
        &ReplicaWindow::regionCaptureChanged,
        this,
        &MainWindow::schedulePersistReplicas);
    connect(
        window,
        &ReplicaWindow::visibilityChanged,
        this,
        &MainWindow::schedulePersistReplicas);
    connect(
        window,
        &ReplicaWindow::activeColorLogicSlotChanged,
        this,
        &MainWindow::schedulePersistReplicas);
    connect(
        row,
        &ReplicaRow::replicaVisibilityChanged,
        this,
        &MainWindow::schedulePersistReplicas);
    connect(row, &ReplicaRow::positionEditRequested, this, &MainWindow::schedulePersistReplicas);
    connect(row, &ReplicaRow::scalePercentageEdited, this, &MainWindow::schedulePersistReplicas);
    connect(window, &ReplicaWindow::settingsChanged, this, &MainWindow::schedulePersistReplicas);
    connect(
        row,
        &ReplicaRow::collapseChanged,
        this,
        &MainWindow::schedulePersistReplicas);
    connect(
        row,
        &ReplicaRow::collapseChanged,
        this,
        [this, id = window->replicaId()](bool collapsed) {
            synchronizeReplicaGroupCollapse(id, collapsed);
        });
}
