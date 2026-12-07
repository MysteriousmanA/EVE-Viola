#pragma once

#include <functional>

#include <QHash>
#include <QObject>
#include <QPair>
#include <QPointer>

#include "config/config_types.h"
#include "features/replica/replica_manager.h"

class AudioFeedbackManager;

class ColorLogicFeedback final : public QObject {
public:
    enum class Result { Pending, Completed, Failed };

    struct Request {
        TriggerFeedback kind;
        ReplicaId owner;
        quint64 token;
        QString audioPath;
        bool completeEmptyAudio{};
    };

    using Completion = std::function<void(bool)>;
    // True transfers acknowledgement to the popup. False leaves completion to the caller.
    using ShowPopup = std::function<bool(std::function<void()>)>;

    explicit ColorLogicFeedback(AudioFeedbackManager& audio);
    ~ColorLogicFeedback() override;
    [[nodiscard]] Result start(const Request& request, const ShowPopup& showPopup, Completion completed);
    void cancelAudio(ReplicaId owner, quint64 token);
    void cancelAllAudio();

private:
    void finishAudio(ReplicaId owner, quint64 token, bool success);

    QPointer<AudioFeedbackManager> audio_;
    QHash<QPair<ReplicaId, quint64>, Completion> pendingAudio_;
};
