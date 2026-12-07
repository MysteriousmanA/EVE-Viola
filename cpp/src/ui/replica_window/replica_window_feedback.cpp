#include "ui/replica_window.h"
#include "app/activation_coordinator.h"

#include <utility>

void ReplicaWindow::setDesktopPetMode(DesktopPetMode mode)
{
    if (!isValidDesktopPetMode(mode) || desktopPetMode_ == mode) {
        return;
    }
    desktopPetMode_ = mode;
    colorLogicEngine_.resetNotificationObservation();
    activation_.cancelAutomaticActivation(replicaId_);
    applyColorLogicEffects(colorLogicEngine_.resetPendingFeedback());
    if (mode != DesktopPetMode::Resident) { setVisible(false); }
}

void ReplicaWindow::applyColorLogicEffects(const QList<ColorLogicEffect>& effects)
{
    QList<ColorLogicEffect> pending = effects;
    while (!pending.isEmpty()) {
        const ColorLogicEffect effect = pending.takeFirst();
        switch (effect.kind) {
        case ColorLogicEffectKind::Triggered: {
            handleColorLogicTrigger(effect);
            // Trigger listeners can close the window or invalidate the feedback synchronously.
            if (isClosing()) { return; }
            if (!colorLogicEngine_.hasPendingFeedback(effect.feedbackId)) {
                break;
            }
            const auto result = feedback_.start({
                .kind = effect.feedback,
                .owner = replicaId_,
                .token = effect.feedbackId,
                .audioPath = effect.audioPath,
                .completeEmptyAudio = true,
            },
                [this](std::function<void()> completed) {
                    if (!canRevealColorLogicPopup()) { return false; }
                    popupRevealed_ = true;
                    localPopupCompleted_ = std::move(completed);
                    revealColorLogicPopup();
                    return true;
                },
                [this, id = effect.feedbackId](bool success) {
                    applyColorLogicEffects(success ? colorLogicEngine_.feedbackCompleted(id)
                                                   : colorLogicEngine_.feedbackFailed(id));
                });
            if (result != ColorLogicFeedback::Result::Pending) {
                auto followUp = result == ColorLogicFeedback::Result::Completed
                    ? colorLogicEngine_.feedbackCompleted(effect.feedbackId)
                    : colorLogicEngine_.feedbackFailed(effect.feedbackId);
                followUp.append(std::move(pending));
                pending = std::move(followUp);
            }
            break;
        }
        case ColorLogicEffectKind::CancelAudio:
            feedback_.cancelAudio(replicaId_, effect.feedbackId);
            break;
        case ColorLogicEffectKind::SwitchActiveSlot:
            applyColorLogicBorder();
            emit activeColorLogicSlotChanged(colorLogicEngine_.activeSlot());
            break;
        case ColorLogicEffectKind::SetFlashActive:
            activation_.setAutomaticTriggerActive(replicaId_, effect.flashActive);
            setFlashActive(effect.flashActive);
            break;
        }
    }
}

bool ReplicaWindow::canRevealColorLogicPopup() const
{
    return !isClosing() && !isVisible()
        && desktopPetMode_ == DesktopPetMode::Resident && !presentationSuppressed_;
}

void ReplicaWindow::revealColorLogicPopup()
{
    setVisible(true);
    raise();
    activateWindow();
    emit visibilityChanged(true);
}

bool ReplicaWindow::showSharedColorLogicPopup(quint64 token, std::function<void()> completed)
{
    if (!canRevealColorLogicPopup()) { return false; }
    sharedPopupCallbacks_.insert(token, std::move(completed));
    revealColorLogicPopup();
    return true;
}

void ReplicaWindow::cancelSharedColorLogicPopup(quint64 token)
{
    sharedPopupCallbacks_.remove(token);
}

void ReplicaWindow::acknowledgeColorLogicPopups()
{
    if (!sharedPopupCallbacks_.isEmpty()) {
        const auto callbacks = std::exchange(sharedPopupCallbacks_, {});
        setVisible(false);
        emit visibilityChanged(false);
        for (const auto& callback : callbacks) { callback(); }
    }
    if (auto completed = std::exchange(localPopupCompleted_, {})) {
        setVisible(false);
        emit visibilityChanged(false);
        completed();
    }
}
