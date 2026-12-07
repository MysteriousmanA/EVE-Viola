#include "platform/qt_audio_channel.h"
#include "runtime/audio_feedback_manager.h"

#include <utility>

#include <QAudioDevice>
#include <QAudioOutput>
#include <QFileInfo>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QTimer>
#include <QUrl>

namespace {

class QtAudioChannelBackend final : public AudioChannelBackend {
public:
    using AudioChannelBackend::AudioChannelBackend;

    bool playFile(quint64 attemptId, const QString& path) override
    {
        const QFileInfo file(path);
        if (path.trimmed().isEmpty() || !file.isFile() || !file.isReadable()) {
            return false;
        }

        stopPlayback();

        const auto outputDevice = QMediaDevices::defaultAudioOutput();
        if (outputDevice.isNull()) {
            QTimer::singleShot(0, this, [this, attemptId] {
                emit playbackFailed(attemptId, QStringLiteral("no_audio_output"));
            });
            return true;
        }

        audioOutput_ = new QAudioOutput(outputDevice, this);
        player_ = new QMediaPlayer(this);
        player_->setAudioOutput(audioOutput_);
        connect(
            player_,
            &QMediaPlayer::playbackStateChanged,
            this,
            [this, attemptId](QMediaPlayer::PlaybackState state) {
                if (state == QMediaPlayer::PlayingState) {
                    emit playbackStarted(attemptId);
                }
            });
        connect(
            player_,
            &QMediaPlayer::mediaStatusChanged,
            this,
            [this, attemptId](QMediaPlayer::MediaStatus status) {
                if (status == QMediaPlayer::EndOfMedia) {
                    emit playbackFinished(attemptId);
                } else if (status == QMediaPlayer::InvalidMedia) {
                    emit playbackFailed(attemptId, QStringLiteral("invalid_media"));
                }
            });
        connect(
            player_,
            &QMediaPlayer::errorOccurred,
            this,
            [this, attemptId](QMediaPlayer::Error error, const QString& errorText) {
                emit playbackFailed(
                    attemptId,
                    QStringLiteral("player_error_%1:%2")
                        .arg(static_cast<int>(error))
                        .arg(errorText));
            });

        player_->setSource(QUrl::fromLocalFile(file.absoluteFilePath()));
        player_->play();
        return true;
    }

    void stopPlayback() override
    {
        if (player_ != nullptr) {
            auto* player = std::exchange(player_, nullptr);
            player->stop();
            player->deleteLater();
        }
        if (audioOutput_ != nullptr) {
            auto* output = std::exchange(audioOutput_, nullptr);
            output->deleteLater();
        }
    }

private:
    QAudioOutput* audioOutput_{};
    QMediaPlayer* player_{};
};

} // namespace

AudioChannelBackend* createQtAudioChannel(QObject* parent)
{
    return new QtAudioChannelBackend(parent);
}
