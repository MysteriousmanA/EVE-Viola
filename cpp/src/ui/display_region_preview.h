#pragma once

#include <cstdint>

#include <QDialog>
#include <QPointer>

#include "config/config_types.h"
#include "platform/window_info.h"

class DisplayRegionCanvas;
class StatisticsCoordinator;

class DisplayRegionPreview final : public QDialog {
public:
    DisplayRegionPreview(StatisticsCoordinator& frames, const QList<WindowInfo>& sources,
                         const RegionPreset& preset, QWidget* parent);
    ~DisplayRegionPreview() override;
    std::uintptr_t sourceWindow() const { return source_; }
    QSize sourceFrameSize() const;
    QRect displayRegion() const;
    QRect monitorRegion() const;

private:
    void cancelRequest();
    QPointer<StatisticsCoordinator> frames_;
    DisplayRegionCanvas* canvas_{};
    std::uintptr_t source_{};
    quint64 request_{};
};
