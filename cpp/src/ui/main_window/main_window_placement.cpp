#include "ui/main_window.h"

#include <algorithm>

#include <QDir>
#include <QEvent>
#include <QGuiApplication>
#include <QJsonArray>
#include <QScreen>
#include <QWindow>

#include "config/json_document_io.h"

namespace {

constexpr auto kPlacementFile = "mainWindow.json";

QJsonArray rectToJson(const QRect& rect)
{
    return {rect.x(), rect.y(), rect.width(), rect.height()};
}

QRect rectFromJson(const QJsonValue& value)
{
    const auto rect = value.toArray();
    if (rect.size() != 4) {
        return {};
    }
    const int x = rect[0].toInt(QWIDGETSIZE_MAX + 1);
    const int y = rect[1].toInt(QWIDGETSIZE_MAX + 1);
    const int width = rect[2].toInt();
    const int height = rect[3].toInt();
    // Leave room for coordinate and size arithmetic even if the cache was edited.
    if (x < -QWIDGETSIZE_MAX || x > QWIDGETSIZE_MAX
        || y < -QWIDGETSIZE_MAX || y > QWIDGETSIZE_MAX
        || width <= 0 || width > QWIDGETSIZE_MAX || height <= 0 || height > QWIDGETSIZE_MAX) {
        return {};
    }
    return QRect(x, y, width, height);
}

QScreen* restoreScreen(const QJsonObject& placement, const QRect& previousArea)
{
    const auto name = placement.value(QStringLiteral("screenName")).toString();
    const auto serial = placement.value(QStringLiteral("screenSerial")).toString();
    QScreen* best = nullptr;
    int bestMatch = 0;
    int bestDistance = 0;
    for (auto* candidate : QGuiApplication::screens()) {
        const auto candidateSerial = candidate->serialNumber();
        const bool hasSerials = !serial.isEmpty() && serial != QStringLiteral("-")
            && !candidateSerial.isEmpty() && candidateSerial != QStringLiteral("-");
        if (hasSerials && candidateSerial != serial) {
            continue;
        }
        const int match = (hasSerials ? 2 : 0) + (candidate->name() == name ? 1 : 0);
        const int distance = (candidate->availableGeometry().topLeft() - previousArea.topLeft())
                                 .manhattanLength();
        if (match > bestMatch || (match > 0 && match == bestMatch && distance < bestDistance)) {
            best = candidate;
            bestMatch = match;
            bestDistance = distance;
        }
    }
    return best != nullptr ? best : QGuiApplication::primaryScreen();
}

int remapOffset(int offset, int previousTravel, int currentTravel)
{
    if (previousTravel <= 0 || currentTravel <= 0) {
        return 0;
    }
    return qRound(qreal(qBound(0, offset, previousTravel)) / previousTravel * currentTravel);
}

} // namespace

void MainWindow::restoreWindowPlacement()
{
    const QString path = QDir(services_.persistence.directoryPath()).filePath(QLatin1String(kPlacementFile));
    if (!ConfigDocumentIO::readJsonObject(path, &savedWindowPlacement_, nullptr)) {
        return;
    }
    const QRect previousFrame = rectFromJson(savedWindowPlacement_.value(QStringLiteral("frame")));
    const QSize previousSize(savedWindowPlacement_.value(QStringLiteral("clientWidth")).toInt(),
                             savedWindowPlacement_.value(QStringLiteral("clientHeight")).toInt());
    const QRect previousArea = rectFromJson(savedWindowPlacement_.value(QStringLiteral("workArea")));
    if (!isWindow() || !previousFrame.isValid() || previousSize.isEmpty() || !previousArea.isValid()) {
        return;
    }
    auto* target = restoreScreen(savedWindowPlacement_, previousArea);
    if (target == nullptr || !target->availableGeometry().isValid()) {
        return;
    }

    setScreen(target);
    // Create the native frame before moving so Qt can apply the target monitor's margins.
    create();
    const QRect available = target->availableGeometry();
    const QSize frameExtra = (previousFrame.size() - previousSize).expandedTo(QSize(0, 0));
    const QRect titleBar(previousFrame.topLeft(), QSize(previousFrame.width(), qMax(1, frameExtra.height())));
    const auto screens = QGuiApplication::screens();
    const auto titleBarIsVisible = [&titleBar](const QScreen* screen) {
        const QRect visible = screen->availableGeometry().intersected(titleBar);
        return visible.width() >= qMin(120, titleBar.width())
            && visible.height() >= qMax(1, titleBar.height() / 2);
    };
    if (available == previousArea && std::any_of(screens.cbegin(), screens.cend(), titleBarIsVisible)) {
        resize(previousSize);
        move(previousFrame.topLeft());
    } else {
        const QSize clientSize = previousSize.boundedTo(available.size() - frameExtra)
            .expandedTo(minimumSize()).boundedTo(maximumSize());
        const QSize frameSize = clientSize + frameExtra;
        const QPoint offset = previousFrame.topLeft() - previousArea.topLeft();
        const QPoint framePosition = available.topLeft() + QPoint(
            remapOffset(offset.x(), previousArea.width() - previousFrame.width(),
                        available.width() - frameSize.width()),
            remapOffset(offset.y(), previousArea.height() - previousFrame.height(),
                        available.height() - frameSize.height()));
        resize(clientSize);
        move(framePosition);
    }
    if (savedWindowPlacement_.value(QStringLiteral("maximized")).toBool()) {
        setWindowState(windowState() | Qt::WindowMaximized);
    }
}

void MainWindow::trackPlacementScreen(QScreen* screen)
{
    if (screen != nullptr) {
        connect(screen, &QScreen::availableGeometryChanged, this, &MainWindow::saveWindowPlacement,
                Qt::UniqueConnection);
    }
    saveWindowPlacement();
}

void MainWindow::saveWindowPlacement()
{
    if (!isWindow() || !isVisible() || isMinimized() || isFullScreen()) {
        return;
    }
    const auto* currentScreen = screen();
    const auto* handle = windowHandle();
    const QRect current = normalGeometry();
    if (currentScreen == nullptr || handle == nullptr || !current.isValid()
        || !currentScreen->availableGeometry().isValid()) {
        return;
    }
    const QRect frame = isMaximized() ? current.marginsAdded(handle->frameMargins()) : frameGeometry();
    const QJsonObject placement{
        {QStringLiteral("frame"), rectToJson(frame)},
        {QStringLiteral("clientWidth"), current.width()},
        {QStringLiteral("clientHeight"), current.height()},
        {QStringLiteral("workArea"), rectToJson(currentScreen->availableGeometry())},
        {QStringLiteral("screenName"), currentScreen->name()},
        {QStringLiteral("screenSerial"), currentScreen->serialNumber()},
        {QStringLiteral("maximized"), isMaximized()},
    };
    if (placement == savedWindowPlacement_) {
        return;
    }

    QDir directory(services_.persistence.directoryPath());
    // Commit during the geometry event so forced termination can use the saved position.
    if ((directory.exists() || directory.mkpath(QStringLiteral(".")))
        && ConfigDocumentIO::writeJsonObjectAtomically(
            directory.filePath(QLatin1String(kPlacementFile)), placement, nullptr)) {
        savedWindowPlacement_ = placement;
    }
}

bool MainWindow::event(QEvent* event)
{
    const bool handled = QMainWindow::event(event);
    switch (event->type()) {
    case QEvent::Show:
        if (auto* handle = windowHandle(); handle != nullptr) {
            connect(handle, &QWindow::screenChanged, this, &MainWindow::trackPlacementScreen,
                    Qt::UniqueConnection);
            trackPlacementScreen(handle->screen());
        }
        break;
    case QEvent::Move:
    case QEvent::Resize:
    case QEvent::WindowStateChange:
        saveWindowPlacement();
        break;
    default:
        break;
    }
    return handled;
}
