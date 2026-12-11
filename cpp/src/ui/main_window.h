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
#include "ui/configuration_persistence_coordinator.h"
#include "ui/replica_registry.h"

class AccountSwitchController;
class ActivationCoordinator;
class RegionCaptureController;
class ReplicaRestoreCoordinator;
class ReplicaLifecycleCoordinator;
class WindowCatalog;
struct WindowSnapshot;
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
enum class RegionPresetEdit;
class ColorLogicCoordinator;
class WindowColorLogicRuntime;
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
    void connectPersistenceWarnings();
    void initializeReplicaOverlapOrder();
    void startQuickSwitch();

    [[nodiscard]] const ReplicaRegistry& registry() const noexcept;
    void presentReplica(ReplicaWindow* window, ReplicaRow* row, const QList<WindowInfo>& sourceOptions);
    void onReplicasRemoved(const QList<ReplicaId>& ids);
    void closeReplica(ReplicaId id);
    void closeAllReplicas();
    void requestQuit();
    [[noreturn]] void forceQuit();
    void refreshSummary();
    void updateFlashAggregate();
    [[nodiscard]] ReplicaConfig replicaConfigFor(
        ReplicaId id,
        ReplicaConfig config) const;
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
    void refreshHomePage();
    void rebuildReplicas();
    void setupTray();
    void setupGameRestoreMonitoring();
    void setupPagePartitionEveMonitoring();
    void refreshPagePartitionWindows(const WindowSnapshot& snapshot);
    void restoreWorkspace(bool rebuild);
    void applyWindowSnapshot(const WindowSnapshot& snapshot);
    [[nodiscard]] QWidget* buildHomePage();
    [[nodiscard]] QWidget* buildReplicaListPage();
    [[nodiscard]] QWidget* buildRegionPresetPage();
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
    void applyPresetEdit(const RegionPreset& preset, const QRect& previousMonitor, RegionPresetEdit edit);
    void persistConfiguration();

    NativeGateway& gateway_;
    std::unique_ptr<ActivationCoordinator> activation_;
    WindowCatalog* windowCatalog_{};
    AccountSwitchController* accountSwitchController_{};
    RegionCaptureController* regionCaptureController_{};
    StatisticsCoordinator* statisticsCoordinator_{};
    AudioFeedbackManager* audioFeedbackManager_{};
    WindowColorLogicRuntime* windowColorLogicRuntime_{};
    ReplicaController replicaController_;
    RuntimePolicy runtimePolicy_;
    QJsonObject savedWindowPlacement_;
    AppConfig config_;
    ConfigurationPersistenceCoordinator persistence_;
    QHash<ReplicaId, Qt::WindowStates> suppressedWindowStates_;
    HomePage* homePage_{};
    HomeController* homeController_{};
    ReplicaListPage* replicaListPage_{};
    RegionPresetPage* regionPresetPage_{};
    RegionPresetController* regionPresetController_{};
    QuickSwitchController* quickSwitchController_{};
    PagePartitionPage* pagePartitionPage_{};
    FrontmostWindowMonitor* partitionWindowMonitor_{};
    DesktopPetPage* desktopPetPage_{};
    std::unique_ptr<QuickSwitchService> quickSwitchService_;
    QTimer* replicaOverlapOrderTimer_{};
    QTabWidget* mainTabs_{};
    QSystemTrayIcon* trayIcon_{};
    QMenu* trayMenu_{};
    bool quitRequested_{false};
    bool closing_{false};
    std::unique_ptr<ReplicaLifecycleCoordinator> replicaLifecycle_;
    std::unique_ptr<ReplicaRestoreCoordinator> replicaRestore_;
    std::unique_ptr<ColorLogicCoordinator> colorLogic_;
};
