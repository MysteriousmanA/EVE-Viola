#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QRect>

// Every tile is BGRA, in request order. A null tile means no client pixels intersect.
struct RegionFrame {
    QSize clientSize;
    QList<QImage> tiles;
    QString error;
    QString borderStatus;
};

using RegionReader = std::function<RegionFrame(std::uintptr_t, const QList<std::optional<QRect>>&)>;
RegionReader createGraphicsCaptureReader();

class RegionReadback final : public QObject {
    Q_OBJECT
public:
    void setEnabled(bool enabled);
    bool enabled() const { return generation_.load() & 1u; }
    quint64 generation() const { return generation_.load(); }
    std::optional<RegionFrame> tryRead(const RegionReader& overrideReader, std::uintptr_t hwnd,
                                      const QList<std::optional<QRect>>& regions);
signals:
    void statusChanged(quint64 generation, const QString& message);
private:
    struct Source {
        std::chrono::steady_clock::time_point retryAfter{};
        QString error;
    };
    // Odd generations enable WGC. A toggle invalidates earlier worker messages.
    std::atomic<quint64> generation_{0};
    QMutex mutex_;
    RegionReader reader_;
    QHash<std::uintptr_t, Source> sources_;
    QString lastMessage_;
};
