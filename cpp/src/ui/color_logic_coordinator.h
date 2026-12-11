#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>

#include "features/replica/replica_manager.h"
#include "ui/logic_binding_runtime.h"

struct WindowSnapshot;
class ReplicaController;
class ReplicaRestoreCoordinator;
class ReplicaRow;
class ReplicaWindow;
class QWidget;
class WindowCatalog;
class WindowColorLogicRuntime;

// Coordinates the rule editor, account bindings and live replica targets.
// The host owns the pages and decides when to save or resume game monitoring.
class ColorLogicCoordinator final : public QObject {
    Q_OBJECT
public:
    struct Settings {
        QList<ColorRule>& colorRules;
        int& nextColorRuleNumber;
        QList<LogicBindingConfig>& logicBindings;
        QList<RegionPreset>& regionPresets;
        QList<PixelColorTarget>& colorTolerances;
    };

    ColorLogicCoordinator(Settings config, WindowCatalog& catalog,
        ReplicaController& replicas, ReplicaRestoreCoordinator& restore,
        const QHash<ReplicaId, ReplicaWindow*>& windows, const QHash<ReplicaId, ReplicaRow*>& rows,
        WindowColorLogicRuntime& runtime, QObject* parent);

    QWidget* buildRulePage(QWidget* host);
    QWidget* buildLogicListPage();
    void refreshRules();
    void refreshWindows();
    void refreshReplicaTargets();
    void refreshReplicaPresetSettings(bool updateColors);
    void refreshBindings(bool force = false, bool createMissing = false);
    void applySnapshot(const WindowSnapshot& snapshot, bool createMissing = false, bool force = false);
    void applyShortcut(int fromRule, int toRule, quintptr source, bool requireTriggered);
    void setAccountEnabled(const QString& title, bool enabled);
    const QStringList& disabledAccounts() const noexcept { return disabledAccounts_; }
    void stop();

signals:
    void rulesChanged(const QList<ColorRule>& rules);
    void persistRequested();
    void bindingsEdited();
    void ruleViewChanged();
    void bindingViewChanged();

private:
    [[nodiscard]] QList<ReplicaConfig> regionTemplates() const;

    Settings config_;
    WindowCatalog& catalog_;
    ReplicaController& replicas_;
    ReplicaRestoreCoordinator& restore_;
    const QHash<ReplicaId, ReplicaWindow*>& windows_;
    const QHash<ReplicaId, ReplicaRow*>& rows_;
    WindowColorLogicRuntime& runtime_;
    LogicBindingRuntime bindings_;
    QList<WindowInfo> displayedSources_;
    QStringList disabledAccounts_; // Session only. Never write these switches to the bindings.
    bool refreshing_{};
    bool stopped_{};
};
