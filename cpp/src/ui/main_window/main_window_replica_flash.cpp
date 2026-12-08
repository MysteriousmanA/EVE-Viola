#include "ui/main_window.h"

#include "ui/replica_window.h"

void MainWindow::updateFlashAggregate()
{
    bool anyFlashing = false;
    for (auto* window : windows_) {
        if (window->isFlashActive()) {
            anyFlashing = true;
            break;
        }
    }
    for (auto* window : windows_) {
        window->setGlobalFlashState(anyFlashing);
    }
}
