#include "runtime/color_logic_feedback.h"

#include <utility>

#include "runtime/audio_feedback_manager.h"

ColorLogicFeedback::ColorLogicFeedback(AudioFeedbackManager& audio)
    : audio_(&audio)
{
    connect(&audio, &AudioFeedbackManager::feedbackCompleted, this,
        [this](ReplicaId owner, quint64 token) { finishAudio(owner, token, true); });
    connect(&audio, &AudioFeedbackManager::feedbackFailed, this,
        [this](ReplicaId owner, quint64 token) { finishAudio(owner, token, false); });
}

ColorLogicFeedback::~ColorLogicFeedback()
{
    cancelAllAudio();
}

ColorLogicFeedback::Result ColorLogicFeedback::start(
    const Request& request, const ShowPopup& showPopup, Completion completed)
{
    switch (request.kind) {
    case TriggerFeedback::None:
        return Result::Completed;
    case TriggerFeedback::Popup:
        return showPopup([completed = std::move(completed)] { completed(true); })
            ? Result::Pending : Result::Completed;
    case TriggerFeedback::Audio:
        if (request.completeEmptyAudio && request.audioPath.isEmpty()) {
            return Result::Completed;
        }
        if (audio_ && audio_->request(request.owner, request.token, request.audioPath)
                == AudioRequestDisposition::Joined) {
            pendingAudio_.insert({request.owner, request.token}, std::move(completed));
            return Result::Pending;
        }
        return Result::Failed;
    }
    return Result::Failed;
}

void ColorLogicFeedback::cancelAudio(ReplicaId owner, quint64 token)
{
    if (pendingAudio_.remove({owner, token}) && audio_) {
        audio_->cancel(owner, token);
    }
}

void ColorLogicFeedback::cancelAllAudio()
{
    const auto pending = std::exchange(pendingAudio_, {});
    if (audio_) {
        for (auto key = pending.keyBegin(); key != pending.keyEnd(); ++key) {
            audio_->cancel(key->first, key->second);
        }
    }
}

void ColorLogicFeedback::finishAudio(ReplicaId owner, quint64 token, bool success)
{
    if (const auto completed = pendingAudio_.take({owner, token})) {
        completed(success);
    }
}
