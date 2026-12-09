#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>

#include <QRect>
#include <QSize>
#include <QString>

#include "eve_viola_native.h"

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

    struct Operations {
        decltype(&eve_viola_thumbnail_source_size) sourceSize{};
        decltype(&eve_viola_thumbnail_update) update{};
        decltype(&eve_viola_thumbnail_destroy) destroy{};
        QSize (*clientSize)(std::uintptr_t){};
        std::uintptr_t sourceHwnd{};
    };

    ThumbnailHandle(Operations operations, std::uintptr_t handle) noexcept;
    void reset() noexcept;

    Operations operations_;
    std::uintptr_t handle_{};
};
