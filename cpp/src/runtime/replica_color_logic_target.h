#pragma once

#include <functional>
#include <optional>

#include <QObject>

#include "features/color_rule/window_color_logic_visuals.h"
#include "features/replica/pixel_statistics_calculator.h"

class ReplicaColorLogicTarget : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    [[nodiscard]] virtual bool isClosing() const = 0;
    [[nodiscard]] virtual std::optional<quintptr> sourceHandle() const = 0;
    [[nodiscard]] virtual int statisticsIntervalMs() const = 0;
    virtual void enableSharedLogic() = 0;
    virtual void setRequiredColors(const QList<PixelColorTarget>& targets) = 0;
    virtual void applyVisualState(const WindowColorLogicVisualState& state) = 0;
    virtual void announceTrigger(int ruleNumber) = 0;
    virtual void notifyTrigger(int ruleNumber) = 0;
    [[nodiscard]] virtual bool showPopup(quint64 token, std::function<void()> completed) = 0;
    virtual void cancelPopup(quint64 token) = 0;
    virtual void clearPopups() = 0;

signals:
    void activeColorsUpdated(const QList<PixelColorTarget>& colors);
    void statisticsAvailable(const PixelStatistics& statistics);
    void statisticsUnavailable();
    void sourceChanged();
    void toggleRequested();
    void closed();
};
