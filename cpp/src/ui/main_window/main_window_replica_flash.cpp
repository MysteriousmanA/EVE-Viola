#include "ui/main_window.h"

#include "ui/replica_window.h"

void MainWindow::updateFlashAggregate()
{
    const auto windows = registry().windows();
    bool anyFlashing = false;
    for (auto* window : windows) {
        if (window->isFlashActive()) {
            anyFlashing = true;
            break;
        }
    }
    for (auto* window : windows) {
        window->setGlobalFlashState(anyFlashing);
    }
}
