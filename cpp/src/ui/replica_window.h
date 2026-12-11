#pragma once

#include <functional>
#include <memory>
#include <optional>

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QWidget>

#include "config/app_config.h"
#include "runtime/color_logic_feedback.h"
#include "features/color_rule/color_logic_engine.h"
#include "features/desktop_pet/desktop_pet_mode.h"
#include "features/replica/pixel_statistics.h"
#include "features/replica/replica_manager.h"
#include "features/replica/replica_region_capture.h"
#include "features/replica/replica_thumbnail_recovery.h"
#include "ui/replica_window_services.h"

class QLabel;
class QMenu;
class QCloseEvent;
class QContextMenuEvent;
class QKeyEvent;
class QMouseEvent;
class QMoveEvent;
class QPaintEvent;
class QResizeEvent;
class QShowEvent;
class QTimer;
class QWheelEvent;

class ActivationCoordinator;
class ReplicaColorLogicTarget;

class ReplicaWindow final : public QWidget {
    Q_OBJECT
    Q_PROPERTY(
        int automaticActivationCooldownMs
        READ automaticActivationCooldownMs
        WRITE setAutomaticActivationCooldownMs)
    Q_PROPERTY(
        bool automaticActivationEnabled
        READ automaticActivationEnabled
        WRITE setAutomaticActivationEnabled)

    friend class ReplicaWindowTest;

public:
    using ClosedCallback = std::function<void(ReplicaId)>;

    explicit ReplicaWindow(
        ReplicaId replicaId,
        ReplicaWindowServices services,
        ActivationCoordinator& activation,
        AudioFeedbackManager& audioFeedbackManager,
        ClosedCallback onClosed = {},
        QWidget* parent = nullptr);
    ~ReplicaWindow() override;

    [[nodiscard]] static QRect aspectFit(
        const QSize& source,
        const QSize& target) noexcept;
    [[nodiscard]] static QRect deviceAspectFit(
        const QSize& source,
        const QSize& logicalTarget,
        qreal devicePixelRatio) noexcept;

    [[nodiscard]] ReplicaId replicaId() const noexcept;
    [[nodiscard]] bool isClosing() const noexcept { return sourceClosing_ || closedNotified_; }
    [[nodiscard]] const std::optional<WindowInfo>& source() const noexcept;
    [[nodiscard]] QSize sourceFrameSize() const;
    [[nodiscard]] QLabel* emptyLabel() const noexcept;
    [[nodiscard]] QMenu* buildContextMenu();

    void selectSource(const WindowInfo& source);
    void selectSourceFull(const WindowInfo& source);
    void selectBindingSource(const WindowInfo& source, const QRect& region, bool provisional);
    struct UnboundSourceState {
        std::optional<QRect> region;
        QMargins margins;
        QSize sourceSize;
        double aspectRatio;
        QString message;
        bool messageHidden;
        bool operator==(const UnboundSourceState&) const = default;
    };
    [[nodiscard]] std::optional<UnboundSourceState> unboundSourceState() const;
    void restoreUnboundSource(const UnboundSourceState& state);
    void setCapturedRegion(const QRect& region);
    void setDisplayMargins(const QMargins& margins);
    [[nodiscard]] QMargins displayMargins() const noexcept { return displayMargins_; }
    [[nodiscard]] QRect displaySourceRegion() const noexcept;
    [[nodiscard]] double contentAspectRatio() const noexcept { return contentAspectRatio_; }

    [[nodiscard]] bool isCapturingRegion() const noexcept;
    [[nodiscard]] const std::optional<QRect>& selectedRegion() const noexcept;
    [[nodiscard]] const std::optional<QRect>& capturedRegion() const noexcept;
    [[nodiscard]] int statisticsIntervalMs() const noexcept;
    [[nodiscard]] QList<PixelColorTarget> statisticsColors() const { return statisticsColors_; }
    [[nodiscard]] bool colorLogicEnabled() const noexcept;
    [[nodiscard]] int activeColorLogicSlot() const noexcept;
    [[nodiscard]] int colorLogicTriggerCount(int slotIndex) const noexcept;
    [[nodiscard]] int colorLogicSlotRule(int slotIndex) const noexcept;
    [[nodiscard]] QColor colorLogicSlotColor(int slotIndex) const noexcept;
    [[nodiscard]] QColor borderColor() const noexcept;
    [[nodiscard]] bool isFlashActive() const noexcept;
    [[nodiscard]] bool raiseOnClickEnabled() const noexcept;
    [[nodiscard]] bool automaticActivationEnabled() const noexcept;
    [[nodiscard]] int automaticActivationCooldownMs() const noexcept;
    [[nodiscard]] ReplicaColorLogicTarget* colorLogicTarget() const noexcept { return colorLogicTarget_.get(); }
    void setGlobalColorLogicManaged(bool managed);
    void setLogicRequiredColors(const QList<PixelColorTarget>& colors);
    void announceSharedColorLogic(int ruleNumber);
    [[nodiscard]] bool showSharedColorLogicPopup(quint64 token, std::function<void()> completed);
    void cancelSharedColorLogicPopup(quint64 token);
    void clearSharedColorLogicPopups() { sharedPopupCallbacks_.clear(); }
    void setSharedFlashActive(bool active);
    void setSharedLogicBorderColor(const QColor& color);


public slots:
    void beginRegionCapture();
    void cancelRegionCapture();
    void setRegionPresets(const QList<RegionPreset>& presets);
    void applyRegionPreset(const RegionPreset& preset);
    void setStatisticsInterval(int milliseconds);
    void setStatisticsColors(const QList<PixelColorTarget>& colors);
    void setColorRules(const QList<ColorRule>& rules);
    void setColorLogicSlot(int slotIndex, int ruleNumber);
    void setColorLogicEnabled(bool enabled);
    void setActiveColorLogicSlot(int slotIndex);
    void setColorLogicSlotColor(int slotIndex, const QColor& color);
    void setGlobalFlashState(bool anyFlashing);
    void setRaiseOnClickEnabled(bool enabled);
    void setAutomaticActivationEnabled(bool enabled);
    void setAutomaticActivationCooldownMs(int milliseconds);
    void setDesktopPetMode(DesktopPetMode mode);
    void setPresentationSuppressed(bool suppressed);
    void setWheelZoomLocked(bool locked);
    void resizeToScalePercentage(double percentage);
    void moveTo(const QPoint& pos);

signals:
    void sourceTitleChanged(const QString& title);
    void sourceUnavailable(const QString& title);
    void regionCaptureChanged(const QString& description);
    void closed(ReplicaId replicaId);
    void regionCaptured(const QRect& sourceRegion);
    void regionPresetApplied(const QString& id, const QString& name);
    void displaySourceSizeChanged(const QSize& size);
    void pixelStatisticsChanged(qint64 redCount, qint64 whiteCount);
    void colorStatisticsChanged(const PixelStatistics& statistics);
    void pixelStatisticsUnavailable();
    void statisticsIntervalChanged(int milliseconds);
    void colorLogicEnabledChanged(bool enabled);
    void settingsChanged();
    void colorLogicTriggered(int ruleNumber);
    void colorLogicNotificationRequested(int ruleNumber);
    void activeColorLogicSlotChanged(int slotIndex);
    void visibilityChanged(bool visible);
    void flashStateChanged(bool active);
    void sharedLogicToggleRequested();
    void positionChanged(const QPoint& pos);
    void sizeChanged(const QSize& size);

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void setVisible(bool visible) override;
    bool nativeEvent(
        const QByteArray& eventType,
        void* message,
        qintptr* result) override;

private:
    static constexpr double kZoomStep = 1.15;
    static constexpr int kBorderWidth = 3;
    static constexpr int kMinimumWindowEdge = 30;
    static constexpr int kLeftPressLongMs = 150;
    static constexpr int kMiddlePressLongMs = 1000;
    static constexpr int kFlashIntervalMs = 350;

    void initializeStatistics();
    void initializeRegionCapture();
    void initializeInput();
    void initializeFlash();
    void initializeSourceMonitoring();

    void updateThumbnail();
    void renewThumbnail();
    [[nodiscard]] ReplicaThumbnailRecovery::SourcePresence sourcePresence(std::uintptr_t hwnd) const;
    void closeUnavailableSource(const QString& title);
    void selectSourceImpl(const WindowInfo& source, bool preserveRegion);
    void setFlashActive(bool active);
    void syncAutomaticActivation();
    void showFailure(const QString& heading, const NativeException& error);
    void finishRegionCapture(bool confirmed);
    void resumeFromCapture();
    void applyContentAspectRatio();
    void configureThumbnail(const ThumbnailHandle& thumbnail) const;
    void updateMinimumSize();
    void enforceAspectRatio();
    [[nodiscard]] QString regionDescription() const noexcept;
    [[nodiscard]] QRect contentRect() const noexcept;
    [[nodiscard]] QRect displayRect() const;
    [[nodiscard]] QRect thumbnailDestinationRect() const;
    [[nodiscard]] std::optional<QRect> mapToSource(
        const QRect& windowRegion) const;
    void syncStatisticsRegistration();
    void acceptFrozenFrame(const QImage& frame);
    void evaluateColorLogic(const PixelStatistics& statistics);
    void handleSourceClick();
    void handleColorLogicTrigger(const ColorLogicEffect& effect, int externalRuleNumber = 0);
    void applyColorLogicEffects(const QList<ColorLogicEffect>& effects);
    [[nodiscard]] bool canRevealColorLogicPopup() const;
    void revealColorLogicPopup();
    void acknowledgeColorLogicPopups();
    void applyColorLogicBorder();
    void toggleActiveColorLogicSlot();

    ReplicaId replicaId_{};
    ReplicaWindowServices services_;
    ActivationCoordinator& activation_;
    ColorLogicFeedback feedback_;
    ClosedCallback onClosed_;
    std::optional<ThumbnailHandle> thumbnail_;
    std::optional<WindowInfo> source_;
    QSize sourceSize_;
    QLabel* emptyLabel_{};
    QPoint dragOrigin_;
    double contentAspectRatio_{0.0};
    QTimer* leftPressTimer_{};
    bool dragging_{false};
    bool manualActivationPending_{false};
    QTimer* middlePressTimer_{};
    bool middleLongPressHandled_{false};
    bool closedNotified_{false};
    bool sourceClosing_{false};
    bool provisionalSource_{false};
    ReplicaThumbnailRecovery thumbnailRecovery_;

    ReplicaRegionCapture regionCapture_;
    // Keep the requested coordinates across resizes. Only the visible intersection is rendered.
    std::optional<QRect> capturedRegion_;
    QMargins displayMargins_;
    QList<RegionPreset> regionPresets_;
    int statisticsIntervalMs_{kDefaultStatisticsIntervalMs};
    qint64 lastRedCount_{};
    qint64 lastWhiteCount_{};
    PixelStatistics lastStatistics_;
    QList<PixelColorTarget> statisticsColors_{defaultPixelColorTargets()};

    bool globalColorLogicManaged_{};
    QList<PixelColorTarget> logicRequiredColors_;
    QHash<quint64, std::function<void()>> sharedPopupCallbacks_;
    ColorLogicEngine colorLogicEngine_;
    QList<ColorRule> appliedColorRules_;
    QColor colorLogicSlotColor_[2]{QColor(46, 204, 64), QColor(41, 121, 255)};
    QColor borderColor_{QColor(255, 255, 255)};
    QColor sharedLogicBorderColor_;
    bool popupRevealed_{false};
    std::function<void()> localPopupCompleted_;
    QTimer* flashTimer_{};
    QTimer* sourceCheckTimer_{};
    bool flashActive_{false};
    bool flashOn_{false};
    bool anyReplicaFlashing_{false};
    bool raiseOnClickEnabled_{true};
    bool wheelZoomLocked_{false};
    bool automaticActivationEnabled_{true};
    DesktopPetMode desktopPetMode_{DesktopPetMode::Resident};
    bool presentationSuppressed_{false};
    int automaticActivationCooldownMs_{kDefaultAutomaticActivationCooldownMs};
    QColor flashColor_{QColor(255, 255, 255)};
    std::unique_ptr<ReplicaColorLogicTarget> colorLogicTarget_;
};
