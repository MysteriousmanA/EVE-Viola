#pragma once

#include <optional>

#include <QColor>
#include <QFrame>
#include <QPoint>
#include <QPointer>
#include <QSize>
#include <QStringList>

#include "config/app_config.h"
#include "platform/native_gateway.h"
#include "features/replica/replica_manager.h"

class QLabel;
class QComboBox;
class QCheckBox;
class QDoubleSpinBox;
class QPushButton;
class QLineEdit;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QMouseEvent;
struct StatisticsWorkloadEstimate;

class ReplicaRow final : public QFrame {
    Q_OBJECT

public:
    explicit ReplicaRow(ReplicaId replicaId, QWidget* parent = nullptr);

    [[nodiscard]] ReplicaId replicaId() const noexcept;
    [[nodiscard]] bool visibilityChecked() const noexcept;
    [[nodiscard]] bool collapsed() const noexcept;
    [[nodiscard]] bool samplingActive() const noexcept { return samplingActive_; }
    void setCollapsedStatistics(int active, int total, const QString& details,
                                const StatisticsWorkloadEstimate& workload);
    void setCollapsedMembers(const QList<ReplicaRow*>& members);
    [[nodiscard]] QString currentRegionPresetId() const noexcept { return currentRegionPresetId_; }
    [[nodiscard]] QString currentRegionPresetName() const noexcept;
    void writeRegionPreset(ReplicaConfig& config) const;
    void restoreRegionPreset(const ReplicaConfig& config);
    [[nodiscard]] QString currentRegionFilterName() const;
    [[nodiscard]] QComboBox* sourceCombo() const noexcept;
    [[nodiscard]] QList<PixelColorTarget> statisticsColors() const { return statisticsColors_; }

public slots:
    void setSourceTitle(const QString& title);
    void setColorLogicSummary(const QString& text);
    void setSourceWindow(const WindowInfo& window);
    void setSourceOptions(const QList<WindowInfo>& windows);
    void setCaptureRegion(const QString& description);
    void setRegionPresets(const QList<RegionPreset>& presets);
    void updateRegionPreset(const RegionPreset& updated);
    void setCurrentRegion(const QRect& region);
    void setCurrentRegionPreset(const QString& id, const QString& name);
    void setCurrentRegionPresetName(const QString& name);
    void setWindowPosition(const QPoint& pos);
    void setWindowSize(const QSize& size);
    void setDisplaySourceSize(const QSize& size);
    void setPixelStatistics(qint64 redCount, qint64 whiteCount);
    void setColorStatistics(const PixelStatistics& statistics);
    void setStatisticsColors(const QList<PixelColorTarget>& colors);
    void clearPixelStatistics();
    void setVisibilityChecked(bool visible);
    void setStatisticsInterval(int milliseconds);
    void setSamplingActive(bool active);
    void setCollapsed(bool collapsed);
    void setGroupPresentation(bool first, int memberCount);
    [[nodiscard]] QPushButton* groupHeader() const { return collapseButton_; }
    [[nodiscard]] QString sourceTitle() const { return sourceTitle_; }

signals:
    void closeRequested();
    void copyRequested();
    void syncToRequested();
    void statisticsIntervalChanged(int milliseconds);
    void samplingActiveChanged();
    void pixelCountsChanged();
    void replicaVisibilityChanged(bool visible);
    void saveRegionPresetRequested();
    void regionRecaptureRequested();
    void regionPresetChanged();
    void sourceSelectionRequested(const WindowInfo& window);
    void sourceOptionsRequested();
    void savedSourceTitleChanged();
    void regionEditRequested(const QRect& region);
    void positionEditRequested(const QPoint& pos);
    void regionPresetSelected(const RegionPreset& preset);
    void collapseChanged(bool collapsed);
    void scalePercentageEdited(double percentage);
    void reorderRequested(ReplicaId sourceId, ReplicaId targetId, bool insertAfter);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void initializeDragHandle();
    void initializeSourceSelection();
    void initializeRegionEditor();
    void initializeGeometryEditor();
    void initializeRegionPresetControls();
    void initializeStatisticsControls();
    void updateCollapsedStatus(int active, int total, const QString& details);
    void refreshStatisticsLabels();
    void refreshCollapsedCounts();
    QString pixelCountsText();
    void initializeVisibilityControls();
    void buildContentLayout();
    void initializeActionControls();
    void buildRowLayout();

    void applyRegionSelection(const QString& id, const QString& name, bool custom);
    void selectRegionPreset(const QString& id, const QString& name);
    void matchCurrentRegion();
    void refreshWindowScale(bool force = false);

    ReplicaId replicaId_{};
    QLabel* badge_{};
    QLabel* colorLogicSummary_{};
    QWidget* compactRow_{};
    QPushButton* detailsButton_{};
    QLabel* regionLabel_{};
    QWidget* contentHost_{};
    QComboBox* sourceCombo_{};
    QString sourceTitle_;
    QLineEdit* regionEdit_{};
    QString lastRegionText_{QStringLiteral("未截取")};
    QLineEdit* positionEdit_{};
    QPoint lastPosition_{};
    QLineEdit* sizeEdit_{};
    QDoubleSpinBox* scaleEdit_{};
    bool scaleEditHasUserInput_{false};
    QSize currentWindowSize_{};
    QSize displaySourceSize_;
    QPoint dragStartPosition_{};
    QComboBox* regionPresetCombo_{};
    QList<RegionPreset> regionPresets_;
    QString currentRegionPresetId_;
    QString currentRegionPresetName_;
    bool customRegion_{false};
    QRect currentRegion_;
    QPushButton* closeButton_{};
    QPushButton* copyButton_{};
    QPushButton* collapseButton_{};
    QPushButton* syncToButton_{};
    QLabel* performanceEstimateLabel_{};
    QWidget* syncActionRow_{};
    bool collapsed_{false};
    QWidget* pixelStatisticsHost_{};
    QLabel* collapsedPixelStatistics_{};
    QList<QPointer<ReplicaRow>> collapsedPeers_;
    QString cachedPixelCounts_;
    QStringList pixelColorNames_;
    QString customColorDetails_;
    QList<QLabel*> pixelStatisticsLabels_;
    std::optional<PixelStatistics> latestStatistics_;
    QList<qsizetype> displayedStatisticsCounts_;
    QList<PixelColorTarget> statisticsColors_;
    QComboBox* statisticsInterval_{};
    QLabel* statisticsStatus_{};
    QLabel* collapsedStatisticsStatus_{};
    bool samplingActive_{false};
    QCheckBox* visibilityCheckBox_{};
    QPushButton* savePresetButton_{};
    QPushButton* regionRecaptureButton_{};
};
