#pragma once

#include <memory>
#include <functional>
#include <chrono>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include <QImage>
#include <QFuture>
#include <QThreadPool>
#include <QList>
#include <QJsonObject>
#include <QRect>
#include <QSize>
#include <QString>

#include "eve_viola_native.h"
#include "features/replica/pixel_statistics_calculator.h"
#include "platform/window_info.h"

class WindowCatalog;

inline constexpr std::uint32_t kExpectedNativeApiVersion = 3;

struct NativeFunctions {
    decltype(&eve_viola_api_version) apiVersion{};
    decltype(&eve_viola_enumerate_eve_windows) enumerateWindows{};
    decltype(&eve_viola_free_window_list) freeWindowList{};
    decltype(&eve_viola_thumbnail_create) createThumbnail{};
    decltype(&eve_viola_thumbnail_source_size) thumbnailSourceSize{};
    decltype(&eve_viola_thumbnail_update) updateThumbnail{};
    decltype(&eve_viola_thumbnail_destroy) destroyThumbnail{};
    decltype(&eve_viola_activate_window) activateWindow{};
    decltype(&eve_viola_capture_window) captureWindow{};
    decltype(&eve_viola_free_pixels) freePixels{};
    // Optional so existing injected function tables keep their behavior.
    decltype(&eve_viola_capture_window_profiled) captureWindowProfiled{};
    decltype(&eve_viola_capture_frame) captureFrame{};
    decltype(&eve_viola_release_frame) releaseFrame{};
    decltype(&eve_viola_resume_thumbnail_source) resumeThumbnailSource{};

    static NativeFunctions linked() noexcept;
    [[nodiscard]] bool isComplete() const noexcept;
};

class NativeException final : public std::runtime_error {
public:
    NativeException(
        QString operation,
        std::int32_t status,
        std::optional<std::uintptr_t> observedForegroundHwnd = std::nullopt);

    [[nodiscard]] const QString& operation() const noexcept;
    [[nodiscard]] std::int32_t status() const noexcept;
    [[nodiscard]] std::optional<std::uintptr_t> observedForegroundHwnd() const noexcept;

private:
    QString operation_;
    std::int32_t status_{};
    std::optional<std::uintptr_t> observedForegroundHwnd_;
};

class ThumbnailHandle final {
public:
    ThumbnailHandle() = default;
    ~ThumbnailHandle() noexcept;

    ThumbnailHandle(const ThumbnailHandle&) = delete;
    ThumbnailHandle& operator=(const ThumbnailHandle&) = delete;
    ThumbnailHandle(ThumbnailHandle&& other) noexcept;
    ThumbnailHandle& operator=(ThumbnailHandle&& other) noexcept;

    [[nodiscard]] bool isValid() const noexcept;
    [[nodiscard]] std::uintptr_t nativeHandle() const noexcept;
    [[nodiscard]] QSize sourceSize() const;
    void update(
        const QRect& source,
        const QRect& destination,
        std::uint8_t opacity = 255,
        bool visible = true) const;

private:
    friend class NativeGateway;

    ThumbnailHandle(NativeFunctions functions, std::uintptr_t handle) noexcept;
    void reset() noexcept;

    NativeFunctions functions_{};
    std::uintptr_t handle_{};
};

struct PixelStatisticsRequest {
    std::optional<QRect> region;
    QList<PixelColorTarget> targets;
};

class NativeGateway final {
public:
    explicit NativeGateway(NativeFunctions functions = NativeFunctions::linked());
    ~NativeGateway();
    [[nodiscard]] WindowCatalog& windowCatalog();

    [[nodiscard]] QList<WindowInfo> listEveWindows() const;
    [[nodiscard]] ThumbnailHandle createThumbnail(
        std::uintptr_t destinationHwnd,
        std::uintptr_t sourceHwnd) const;
    void resumeThumbnailSource(std::uintptr_t hwnd) const;
    std::uintptr_t activateWindow(std::uintptr_t hwnd) const;
    [[nodiscard]] QFuture<std::optional<NativeException>> activateWindowAsync(std::uintptr_t hwnd);
    [[nodiscard]] QImage captureWindow(std::uintptr_t hwnd) const;
    [[nodiscard]] std::function<QImage(std::uintptr_t)> frameCaptureFunction() const;
    [[nodiscard]] QList<std::optional<PixelStatistics>> captureWindowStatistics(
        std::uintptr_t hwnd,
        const QList<std::optional<QRect>>& regions,
        const QList<PixelColorTarget>& targets = {}) const;
    [[nodiscard]] QList<std::optional<PixelStatistics>> captureWindowStatisticsRequests(
        std::uintptr_t hwnd, const QList<PixelStatisticsRequest>& requests,
        QSize* capturedFrameSize = nullptr) const;

private:
    NativeFunctions functions_;
    std::unique_ptr<WindowCatalog> windowCatalog_;
    // Serialize manual clicks across replicas without blocking the application thread.
    QThreadPool manualActivationPool_;
};
