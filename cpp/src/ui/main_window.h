#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMainWindow>
#include <QPointer>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>

#include "config/app_config.h"
#include "runtime/audio_feedback_manager.h"
#include "platform/native_gateway.h"
#include "features/replica/replica_manager.h"
#include "features/replica/replica_controller.h"
#include "runtime/runtime_policy.h"
#include "features/replica/statistics_coordinator.h"

class AccountSwitchController;
class ActivationCoordinator;
class RegionCaptureController;
class ReplicaRestoreCoordinator;
class WindowCatalog;
class FrontmostWindowMonitor;
class QLabel;
class QFrame;
class QCloseEvent;
class QVBoxLayout;
class QScrollArea;
class QScreen;
class QWidget;
class QTimer;
class QTabWidget;
class QRadioButton;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QMenu;
class QSystemTrayIcon;
class ReplicaRow;
class ReplicaWindow;
class HomePage;
class HomeController;
class ReplicaListPage;
class RegionPresetPage;
class RegionPresetController;
class ColorRulePage;
class ColorRuleController;
class WindowColorLogicRuntime;
class LogicBindingRuntime;
class LogicListPage;
class QuickSwitchPage;
class QuickFunctionKeysPage;
class QuickSwitchController;
class PagePartitionPage;
class ExpeditionTimingPage;
class DesktopPetPage;
class QuickSwitchService;
class ScreenRegionCaptureOverlay;

class MainWindow final : public QMainWindow {
    friend class MainWindowTest;
    Q_OBJECT

public:
    explicit MainWindow(NativeGateway& gateway, QWidget* parent = nullptr);
    MainWindow(NativeGateway& gateway, QString configDirectory, QWidget* parent = nullptr);
    ~MainWindow() override;

    [[nodiscard]] ReplicaWindow* createReplica();
    [[nodiscard]] ReplicaWindow* duplicateReplica(ReplicaId id);
    [[nodiscard]] std::size_t activeReplicaCount() const noexcept;
    [[nodiscard]] QList<ReplicaWindow*> replicaWindows() const;
    [[nodiscard]] QList<ReplicaRow*> replicaRows() const;
    [[nodiscard]] QLabel* countLabel() const noexcept;

public slots:
    void showAndActivate();

protected:
    bool event(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void showConfigurationLoadWarning(const QString& loadError);
    void initializeAccountSwitchController();
    void initializeRegionCaptureController();
    void connectWindowCatalogSignals();
    void connectStatisticsShutdown();
    void connectQuickSwitchSignals();
    void buildWindowLayout();
    void restoreWindowPlacement();
    void trackPlacementScreen(QScreen* screen);
    void saveWindowPlacement();
    void initializePersistenceTimer();
    void initializeReplicaOverlapOrder();
    void startQuickSwitch();

    void onReplicaClosed(ReplicaId id);
    void closeAllReplicas();
    void requestQuit();
    [[noreturn]] void forceQuit();
    void refreshSummary();
    void updateFlashAggregate();
    [[nodiscard]] ReplicaWindow* createReplica(
        const QList<WindowInfo>& sourceOptions);
    [[nodiscard]] ReplicaConfig replicaConfigFor(
        ReplicaId id,
        ReplicaConfig config) const;
    void collectReplicaConfigs();
    void applyRuntimePolicy();
    void schedulePersistReplicas();
    void refreshReplicaListSize();
    void previewReplicaLayout();
    void scheduleReplicaOverlapOrder();
    void synchronizeReplicaOverlapOrder();
    void refreshReplicaGroups();
    void refreshReplicaFilters();
    void synchronizeReplicaGroupCollapse(ReplicaId id, bool collapsed);
    void reorderReplicaRow(ReplicaId sourceId, ReplicaId targetId, bool insertAfter);
    void refreshPresetBars();
    void rebuildReplicas();
    void setupTray();
    void setupGameRestoreMonitoring();
    void setupPagePartitionEveMonitoring();
    void refreshPagePartitionWindows();
    [[nodiscard]] QWidget* buildHomePage();
    [[nodiscard]] QWidget* buildReplicaListPage();
    [[nodiscard]] QWidget* buildRegionPresetPage();
    [[nodiscard]] QWidget* buildColorRulePage();
    void connectQuickSwitchPages(QuickSwitchPage& switching, QuickFunctionKeysPage& functions);
    [[nodiscard]] QWidget* buildPagePartitionPage();
    [[nodiscard]] QWidget* buildExpeditionTimingPage();
    [[nodiscard]] QWidget* buildDesktopPetPage();
    void setDesktopPetMode(DesktopPetMode mode);
    void refreshDesktopPetLogicAccounts();
    void connectReplicaSignals(ReplicaWindow* window, ReplicaRow* row);
    void showSyncReplicasDialog(ReplicaId id);
    void saveRegionPresetFromReplica(ReplicaId id);
    void refreshConfigurationPages();
    void refreshRegionPresets();
    void updatePresetRegions(const RegionPreset& preset, const QRect& previousMonitor);
    void refreshReplicaPresetSettings(bool updateColors);
    void refreshColorRules();
    void refreshColorLogicWindows();
    QList<ReplicaConfig> colorLogicTemplates() const;
    QWidget* buildLogicListPage();
    void refreshLogicBindings(bool force = false, bool createMissing = false);
    void applyLogicShortcut(int fromRule, int toRule, quintptr source, bool requireTriggered);
    void persistConfiguration();

    NativeGateway& gateway_;
    std::unique_ptr<ActivationCoordinator> activation_;
    WindowCatalog* windowCatalog_{};
    AccountSwitchController* accountSwitchController_{};
    RegionCaptureController* regionCaptureController_{};
    StatisticsCoordinator* statisticsCoordinator_{};
    AudioFeedbackManager* audioFeedbackManager_{};
    WindowColorLogicRuntime* windowColorLogicRuntime_{};
    LogicBindingRuntime* logicBindingRuntime_{};
    LogicListPage* logicListPage_{};
    bool refreshingLogicBindings_{};
    QStringList disabledColorLogicAccounts_; // Session-only account switches; never serialized.
    ReplicaController replicaController_;
    RuntimePolicy runtimePolicy_;
    JsonConfigStore configStore_;
    QJsonObject savedWindowPlacement_;
    AppConfig config_;
    QHash<ReplicaId, ReplicaWindow*> windows_;
    QHash<ReplicaId, ReplicaRow*> rows_;
    QHash<ReplicaId, Qt::WindowStates> suppressedWindowStates_;
    HomePage* homePage_{};
    HomeController* homeController_{};
    ReplicaListPage* replicaListPage_{};
    RegionPresetPage* regionPresetPage_{};
    RegionPresetController* regionPresetController_{};
    ColorRulePage* colorRulePage_{};
    ColorRuleController* colorRuleController_{};
    QuickSwitchController* quickSwitchController_{};
    PagePartitionPage* pagePartitionPage_{};
    FrontmostWindowMonitor* partitionWindowMonitor_{};
    DesktopPetPage* desktopPetPage_{};
    std::unique_ptr<QuickSwitchService> quickSwitchService_;
    QTimer* persistTimer_{};
    QTimer* replicaOverlapOrderTimer_{};
    QTabWidget* mainTabs_{};
    QSystemTrayIcon* trayIcon_{};
    QMenu* trayMenu_{};
    bool quitRequested_{false};
    bool closing_{false};
    bool configurationWritable_{true};
    std::unique_ptr<ReplicaRestoreCoordinator> replicaRestore_;
};
