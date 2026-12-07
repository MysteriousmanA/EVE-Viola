#include "runtime/window_activation_diagnostics.h"

#include <iterator>
#include <utility>

#include "runtime/runtime_logger.h"

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {

#ifdef Q_OS_WIN
QJsonObject describeWindow(const QString& prefix, HWND hwnd)
{
    const bool isWindow = hwnd != nullptr && IsWindow(hwnd) != FALSE;
    QString title;
    QString processName;
    DWORD processId = 0;
    bool processNameAvailable = false;
    bool isVisible = false;
    bool isTopmost = false;

    if (isWindow) {
        wchar_t titleBuffer[1024]{};
        const int titleLength = GetWindowTextW(
            hwnd, titleBuffer, static_cast<int>(std::size(titleBuffer)));
        if (titleLength > 0) {
            title = QString::fromWCharArray(titleBuffer, titleLength);
        }

        GetWindowThreadProcessId(hwnd, &processId);
        isVisible = IsWindowVisible(hwnd) != FALSE;
        const auto extendedStyle = static_cast<ULONG_PTR>(
            GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
        isTopmost = (extendedStyle & WS_EX_TOPMOST) != 0;

        if (processId != 0) {
            HANDLE process = OpenProcess(
                PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
            if (process != nullptr) {
                wchar_t imagePath[32768]{};
                DWORD imagePathLength = static_cast<DWORD>(std::size(imagePath));
                if (QueryFullProcessImageNameW(
                        process, 0, imagePath, &imagePathLength) != FALSE) {
                    QString fullPath = QString::fromWCharArray(
                        imagePath, static_cast<qsizetype>(imagePathLength));
                    const qsizetype separator = fullPath.lastIndexOf(QChar(u'\\'));
                    processName = separator >= 0
                        ? fullPath.mid(separator + 1)
                        : std::move(fullPath);
                    processNameAvailable = !processName.isEmpty();
                }
                CloseHandle(process);
            }
        }
    }

    return QJsonObject{
        {prefix + QStringLiteral("_hwnd"),
         RuntimeLogger::formatWindowHandle(
             reinterpret_cast<std::uintptr_t>(hwnd))},
        {prefix + QStringLiteral("_title"), title},
        {prefix + QStringLiteral("_process_id"), static_cast<double>(processId)},
        {prefix + QStringLiteral("_process_name"), processName},
        {prefix + QStringLiteral("_process_name_available"), processNameAvailable},
        {prefix + QStringLiteral("_is_window"), isWindow},
        {prefix + QStringLiteral("_is_visible"), isVisible},
        {prefix + QStringLiteral("_is_topmost"), isTopmost},
    };
}

BOOL CALLBACK findFrontmostVisibleWindow(HWND hwnd, LPARAM parameter)
{
    if (IsWindowVisible(hwnd) == FALSE) {
        return TRUE;
    }
    *reinterpret_cast<HWND*>(parameter) = hwnd;
    return FALSE;
}
#endif

QJsonObject captureWindowState(const QString& phase)
{
#ifdef Q_OS_WIN
    QJsonObject fields = describeWindow(
        phase + QStringLiteral("_foreground"), GetForegroundWindow());

    HWND frontmostWindow = nullptr;
    EnumWindows(findFrontmostVisibleWindow,
                reinterpret_cast<LPARAM>(&frontmostWindow));
    const QJsonObject frontmostFields = describeWindow(
        phase + QStringLiteral("_z_order_first_visible"), frontmostWindow);
    for (auto iterator = frontmostFields.constBegin();
         iterator != frontmostFields.constEnd();
         ++iterator) {
        fields.insert(iterator.key(), iterator.value());
    }
    return fields;
#else
    Q_UNUSED(phase);
    return {};
#endif
}

QJsonObject describeActivationCheckForeground(
    std::optional<std::uintptr_t> hwnd)
{
#ifdef Q_OS_WIN
    if (hwnd.has_value()) {
        return describeWindow(
            QStringLiteral("activation_check_foreground"),
            reinterpret_cast<HWND>(*hwnd));
    }
#else
    Q_UNUSED(hwnd);
#endif
    return {};
}

void writeOutcome(const ActivationCoordinator::Outcome& outcome, const QJsonObject& windowStateBefore)
{
    QJsonObject fields{
        {QStringLiteral("origin"), QStringLiteral("color_logic")},
        {QStringLiteral("trigger_event_id"), outcome.triggerEventId},
        {QStringLiteral("replica_id"), static_cast<double>(outcome.replicaId)},
        {QStringLiteral("small_window"), outcome.smallWindowName},
        {QStringLiteral("target_window_title"), outcome.targetWindowTitle},
        {QStringLiteral("target_hwnd"), RuntimeLogger::formatWindowHandle(outcome.targetHwnd)},
        {QStringLiteral("result"), outcome.result},
        {QStringLiteral("reason"), outcome.reason},
    };

    for (auto iterator = windowStateBefore.constBegin();
         iterator != windowStateBefore.constEnd();
         ++iterator) {
        fields.insert(iterator.key(), iterator.value());
    }
    const QJsonObject activationCheckFields = describeActivationCheckForeground(
        outcome.observedForegroundHwnd);
    for (auto iterator = activationCheckFields.constBegin();
         iterator != activationCheckFields.constEnd();
         ++iterator) {
        fields.insert(iterator.key(), iterator.value());
    }
    fields.insert(
        QStringLiteral("activation_check_foreground_available"),
        outcome.observedForegroundHwnd.has_value());
    const QJsonObject windowStateAfter = captureWindowState(QStringLiteral("after"));
    for (auto iterator = windowStateAfter.constBegin();
         iterator != windowStateAfter.constEnd();
         ++iterator) {
        fields.insert(iterator.key(), iterator.value());
    }
    RuntimeLogger::writeEvent(QStringLiteral("window_activation"), std::move(fields));
}

} // namespace

ActivationCoordinator::Diagnostics windowActivationDiagnostics()
{
    return {[] { return captureWindowState(QStringLiteral("before")); }, writeOutcome};
}
