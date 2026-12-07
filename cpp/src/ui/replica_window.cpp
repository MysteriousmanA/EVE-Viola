#include "ui/replica_window.h"
#include "app/activation_coordinator.h"
#include "runtime/replica_color_logic_target.h"

#include <utility>

#include <QCloseEvent>
#include <QLabel>
#include <QSizeGrip>
#include <QTimer>
#include <QVBoxLayout>

namespace {

class ReplicaWindowColorLogicTarget final : public ReplicaColorLogicTarget {
public:
    explicit ReplicaWindowColorLogicTarget(ReplicaWindow& window)
        : window_(window)
    {
        connect(&window_, &ReplicaWindow::colorStatisticsChanged, this,
            &ReplicaColorLogicTarget::statisticsAvailable);
        connect(&window_, &ReplicaWindow::pixelStatisticsUnavailable, this,
            &ReplicaColorLogicTarget::statisticsUnavailable);
        connect(&window_, &ReplicaWindow::sourceTitleChanged, this, &ReplicaColorLogicTarget::sourceChanged);
        connect(&window_, &ReplicaWindow::sharedLogicToggleRequested, this, &ReplicaColorLogicTarget::toggleRequested);
        connect(&window_, &ReplicaWindow::closed, this, &ReplicaColorLogicTarget::closed);
    }

    bool isClosing() const override { return window_.isClosing(); }
    std::optional<quintptr> sourceHandle() const override
    {
        const auto& source = window_.source();
        return source ? std::optional<quintptr>{source->hwnd} : std::nullopt;
    }
    int statisticsIntervalMs() const override { return window_.statisticsIntervalMs(); }
    void enableSharedLogic() override { window_.setGlobalColorLogicManaged(true); }
    void setRequiredColors(const QList<PixelColorTarget>& targets) override
    {
        window_.setLogicRequiredColors(targets);
    }
    void applyVisualState(const WindowColorLogicVisualState& state) override
    {
        window_.setSharedLogicBorderColor(state.borderColor);
        window_.setSharedFlashActive(state.flashing);
    }
    void announceTrigger(int ruleNumber) override { window_.announceSharedColorLogic(ruleNumber); }
    void notifyTrigger(int ruleNumber) override { emit window_.colorLogicNotificationRequested(ruleNumber); }
    bool showPopup(quint64 token, std::function<void()> completed) override
    {
        return window_.showSharedColorLogicPopup(token, std::move(completed));
    }
    void cancelPopup(quint64 token) override { window_.cancelSharedColorLogicPopup(token); }
    void clearPopups() override { window_.clearSharedColorLogicPopups(); }

private:
    ReplicaWindow& window_;
};

} // namespace

ReplicaWindow::ReplicaWindow(
    ReplicaId replicaId,
    ReplicaWindowServices services,
    ActivationCoordinator& activation,
    AudioFeedbackManager& audioFeedbackManager,
    ClosedCallback onClosed,
    QWidget* parent)
    : QWidget(parent)
    , replicaId_(replicaId)
    , services_(std::move(services))
    , activation_(activation)
    , feedback_(audioFeedbackManager)
    , onClosed_(std::move(onClosed))
    , colorLogicTarget_(std::make_unique<ReplicaWindowColorLogicTarget>(*this))
{
    setObjectName(QStringLiteral("replicaWindow"));
    setWindowTitle(QStringLiteral("EVE-Viola 小窗 #%1").arg(replicaId_));
    setWindowFlags(
        Qt::FramelessWindowHint
        | Qt::WindowStaysOnTopHint
        | Qt::Tool);
    updateMinimumSize();
    resize(360, 240);
    setFocusPolicy(Qt::StrongFocus);
    applyColorLogicBorder();

    emptyLabel_ = new QLabel(QStringLiteral("右键选择完整窗口"), this);
    emptyLabel_->setObjectName(QStringLiteral("emptyLabel"));
    emptyLabel_->setAlignment(Qt::AlignCenter);
    emptyLabel_->setAttribute(Qt::WA_TransparentForMouseEvents);
    emptyLabel_->setStyleSheet(QStringLiteral("color: #91A7B3; font-size: 14px;"));

    auto* resizeGrip = new QSizeGrip(this);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 3, 3);
    layout->addWidget(emptyLabel_, 1);
    layout->addWidget(resizeGrip, 0, Qt::AlignRight | Qt::AlignBottom);

    initializeStatistics();
    initializeRegionCapture();
    initializeInput();
    initializeFlash();
    initializeSourceMonitoring();
}

ReplicaWindow::~ReplicaWindow()
{
    colorLogicEngine_.resetNotificationObservation();
    services_.frames.cancel(replicaId_);
    activation_.cancelAutomaticActivation(replicaId_);
    services_.statistics.remove(replicaId_);
    feedback_.cancelAllAudio();
}

ReplicaId ReplicaWindow::replicaId() const noexcept
{
    return replicaId_;
}

QLabel* ReplicaWindow::emptyLabel() const noexcept
{
    return emptyLabel_;
}

void ReplicaWindow::closeEvent(QCloseEvent* event)
{
    colorLogicEngine_.resetNotificationObservation();
    regionCapture_ = {};
    services_.frames.cancel(replicaId_);
    sourceCheckTimer_->stop();
    services_.statistics.remove(replicaId_);
    feedback_.cancelAllAudio();
    sharedPopupCallbacks_.clear();
    localPopupCompleted_ = {};
    thumbnail_.reset();
    source_.reset();
    if (!closedNotified_) {
        closedNotified_ = true;
        if (onClosed_) {
            onClosed_(replicaId_);
        }
        emit closed(replicaId_);
    }
    event->accept();
}
