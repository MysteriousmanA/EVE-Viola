#pragma once

class AudioChannelBackend;
class QObject;

[[nodiscard]] AudioChannelBackend* createQtAudioChannel(QObject* parent);
