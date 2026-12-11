#pragma once

#include <QObject>
#include <QStringList>

#include "config/config_types.h"
#include "ui/logic_binding_runtime.h"

struct WindowSnapshot;
class ReplicaController;
class ReplicaRegistry;
class ReplicaRestoreCoordinator;
class QWidget;
class WindowCatalog;
class WindowColorLogicRuntime;

[[nodiscard]] QHash<QString, QString> boundRegionPresetIds(
    const QList<LogicBindingConfig>& bindings, const QList<RegionPreset>& presets);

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
        const ReplicaRegistry& registry, WindowColorLogicRuntime& runtime, QObject* parent);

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
    bool configureRuntime(const WindowSnapshot& snapshot, bool force, const QString& requiredBinding = {});

    Settings config_;
    WindowCatalog& catalog_;
    ReplicaController& replicas_;
    ReplicaRestoreCoordinator& restore_;
    const ReplicaRegistry& registry_;
    WindowColorLogicRuntime& runtime_;
    LogicBindingRuntime bindings_;
    QList<WindowInfo> displayedSources_;
    QStringList disabledAccounts_; // Session only. Never write these switches to the bindings.
    bool refreshing_{};
    bool preparingShortcut_{};
    bool stopped_{};
};
