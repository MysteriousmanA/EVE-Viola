#include "app/application_shutdown.h"

#include "app/application_services.h"

#include <cstdlib>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

ApplicationShutdown::Result ApplicationShutdown::close(
    bool trayVisible, const std::function<void()>& disableEditing)
{
    if (phase_ == Phase::Closed) { return Result::Closed; }
    if (phase_ != Phase::Running && phase_ != Phase::Draining) { return Result::Busy; }

    if (phase_ == Phase::Running) {
        // Rejecting the capture dialog can synchronously notify other widgets.
        phase_ = Phase::CheckingTray;
        services_.capture.cancelScreenRegionCapture();
        if (!quitRequested_ && trayVisible && services_.config.keepInTray) {
            phase_ = Phase::Running;
            return Result::Hide;
        }

        // A save warning can run a nested event loop. Only the outer close
        // may stop services and advance to the capture barrier.
        services_.colorLogic.stop();
        phase_ = Phase::Stopping;
        services_.restore.stop();
        disableEditing();
        services_.persistence.saveOnClose();
        services_.accounts.stop();
        services_.shortcuts.stop();
        services_.catalog.setMonitoring(false);
        services_.statistics.stop();
        phase_ = Phase::Draining;
    }
    // Also covers idle delivered synchronously by stop().
    if (!services_.statistics.isIdle()) { return Result::WaitingForCapture; }

    clearWorkspace();
    return Result::Closed;
}

void ApplicationShutdown::clearWorkspace()
{
    phase_ = Phase::Clearing;
    services_.workspace.clearWorkspace();
    phase_ = Phase::Closed;
}

void ApplicationShutdown::dispose()
{
    // Direct destruction (including app.exec() returning) never initiates a
    // save. StatisticsCoordinator joins any outstanding work on destruction.
    if (phase_ == Phase::Closed) { return; }
    if (phase_ == Phase::Draining) {
        clearWorkspace();
        return;
    }
    phase_ = Phase::Stopping;
    services_.catalog.setMonitoring(false);
    services_.colorLogic.stop();
    services_.persistence.stop();
    services_.restore.stop();
    services_.capture.cancelScreenRegionCapture();
    services_.accounts.stop();
    services_.shortcuts.stop();
    clearWorkspace();
}

void ApplicationShutdown::forceQuit()
{
#ifdef Q_OS_WIN
    // Even DLL teardown can wait on locks held by a stuck capture thread.
    TerminateProcess(GetCurrentProcess(), EXIT_SUCCESS);
#endif
    std::_Exit(EXIT_SUCCESS);
}
