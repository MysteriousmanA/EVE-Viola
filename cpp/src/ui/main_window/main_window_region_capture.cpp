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
            locateWindowCaptureGeometry,
        },
        runtimePolicy_, this,
        [this](ReplicaId id) { return windows_.value(id); },
        [this](const QString& message, int timeout) { statusBar()->showMessage(message, timeout); },
        [this] { applyRuntimePolicy(); });
}
