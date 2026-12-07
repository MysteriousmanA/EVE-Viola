#include "ui/main_window.h"

#include <QStatusBar>
#include "platform/window_capture_source.h"
#include "platform/window_catalog.h"
#include "ui/region_capture_controller.h"

void MainWindow::initializeRegionCaptureController()
{
    regionCaptureController_ = new RegionCaptureController(
        {
            [this] { return selectWindowCaptureSource(windowCatalog_->windows(true)); },
            [this](std::uintptr_t sourceHwnd) {
                return gateway_.createThumbnail(
                    static_cast<std::uintptr_t>(winId()), sourceHwnd).sourceSize();
            },
            locateWindowCaptureGeometry,
        },
        runtimePolicy_, this,
        [this](ReplicaId id) { return windows_.value(id); },
        [this] { return windows_.values(); },
        [this](const QString& message, int timeout) { statusBar()->showMessage(message, timeout); },
        [this](const QRect& region, int interval, bool replace) { saveRegionPreset(region, interval, replace); },
        [this] { applyRuntimePolicy(); });
}
