#include "ui/replica_binding.h"
#include "features/replica/replica_controller.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"
#include <QPointer>

void ReplicaBinding::attach(ReplicaController& controller, ReplicaWindow& window,
    ReplicaRow& row, QObject* lifetime, std::function<bool()> restoring)
{
    const auto commit = [&controller, id = window.replicaId(), restoring = std::move(restoring)](
        const std::function<void(ReplicaConfig&)>& change) {
        if (!restoring()) { controller.update(id, change); }
    };
    QObject::connect(&window, &ReplicaWindow::settingsChanged, lifetime, [commit, &window] {
        commit([&window](ReplicaConfig& state) {
            state.colorLogicSlotRule[0] = window.colorLogicSlotRule(1);
            state.colorLogicSlotRule[1] = window.colorLogicSlotRule(2);
            state.colorLogicEnabled = window.colorLogicEnabled();
            state.activeColorLogicSlot = window.activeColorLogicSlot();
            state.slotColor1 = window.colorLogicSlotColor(1);
            state.slotColor2 = window.colorLogicSlotColor(2);
            state.statisticsColors = window.statisticsColors();
        });
    });
    QObject::connect(&window, &ReplicaWindow::sourceTitleChanged, lifetime,
        [commit, &window](const QString&) {
            if (window.source()) {
                commit([&window](ReplicaConfig& state) { state.sourceTitle = window.source()->title; });
            }
        });
    QObject::connect(&window, &ReplicaWindow::regionCaptureChanged, lifetime,
        [commit, &window, &row](const QString&) {
            commit([&window, &row](ReplicaConfig& state) {
                state.capturedRegion = window.capturedRegion().value_or(QRect{});
                state.regionPresetName = row.currentRegionPresetName();
            });
        });
    QObject::connect(&row, &ReplicaRow::regionPresetNameChanged, lifetime, [commit, &row] {
        commit([&row](ReplicaConfig& state) { state.regionPresetName = row.currentRegionPresetName(); });
    });
    QObject::connect(&window, &ReplicaWindow::positionChanged, lifetime,
        [commit](const QPoint& position) { commit([position](ReplicaConfig& state) { state.position = position; }); });
    QObject::connect(&window, &ReplicaWindow::sizeChanged, lifetime,
        [commit](const QSize& size) { commit([size](ReplicaConfig& state) { state.size = size; }); });
    QObject::connect(&window, &ReplicaWindow::statisticsIntervalChanged, lifetime,
        [commit](int interval) { commit([interval](ReplicaConfig& state) { state.statisticsIntervalMs = interval; }); });
    QObject::connect(&window, &ReplicaWindow::colorLogicEnabledChanged, lifetime,
        [commit](bool enabled) { commit([enabled](ReplicaConfig& state) { state.colorLogicEnabled = enabled; }); });
    QObject::connect(&window, &ReplicaWindow::activeColorLogicSlotChanged, lifetime,
        [commit](int slot) { commit([slot](ReplicaConfig& state) { state.activeColorLogicSlot = slot; }); });
    QObject::connect(&row, &ReplicaRow::collapseChanged, lifetime,
        [commit](bool collapsed) { commit([collapsed](ReplicaConfig& state) { state.collapsed = collapsed; }); });
    // Qt may defer geometry events while a widget is hidden. Record the
    // accepted command result immediately so autosave still sees that edit.
    const QPointer<ReplicaWindow> target(&window);
    const QPointer<ReplicaRow> view(&row);
    QObject::connect(&row, &ReplicaRow::positionEditRequested, lifetime,
        [commit, target, view](const QPoint&) {
            if (target) {
                commit([target](ReplicaConfig& state) { state.position = target->pos(); });
                if (view) { view->setWindowPosition(target->pos()); }
            }
        });
    QObject::connect(&row, &ReplicaRow::scalePercentageEdited, lifetime,
        [commit, target, view](double) {
            if (target) {
                commit([target](ReplicaConfig& state) { state.size = target->size(); });
                if (view) { view->setWindowSize(target->size()); }
            }
        });
}
