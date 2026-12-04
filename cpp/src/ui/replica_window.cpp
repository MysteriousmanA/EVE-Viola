#include "ui/replica_window.h"
#include "app/activation_coordinator.h"

#include <utility>

#include <QCloseEvent>
#include <QLabel>
#include <QSizeGrip>
#include <QTimer>
#include <QVBoxLayout>

ReplicaWindow::ReplicaWindow(
    ReplicaId replicaId,
    NativeGateway& gateway,
    ActivationCoordinator& activation,
    StatisticsCoordinator& statisticsCoordinator,
    AudioFeedbackManager& audioFeedbackManager,
    ClosedCallback onClosed,
    QWidget* parent)
    : QWidget(parent)
    , replicaId_(replicaId)
    , gateway_(gateway)
    , activation_(activation)
    , statisticsCoordinator_(statisticsCoordinator)
    , audioFeedbackManager_(audioFeedbackManager)
    , onClosed_(std::move(onClosed))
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
    initializeAudioFeedback();
}

ReplicaWindow::~ReplicaWindow()
{
    colorLogicEngine_.resetNotificationObservation();
    statisticsCoordinator_.cancelFrame(replicaId_);
    activation_.cancelAutomaticActivation(replicaId_);
    statisticsCoordinator_.remove(replicaId_);
    audioFeedbackManager_.cancelReplica(replicaId_);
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
    frameCapturePending_ = false;
    statisticsCoordinator_.cancelFrame(replicaId_);
    sourceCheckTimer_->stop();
    statisticsCoordinator_.remove(replicaId_);
    audioFeedbackManager_.cancelReplica(replicaId_);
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
