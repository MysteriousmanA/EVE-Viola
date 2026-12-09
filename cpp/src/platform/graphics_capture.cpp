#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <roapi.h>
#include <dwmapi.h>
#include <d3d11_4.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Security.Authorization.AppCapabilityAccess.h>
#endif

#include "platform/region_readback.h"
#include <QScopeGuard>
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

#ifdef _WIN32
namespace {
using namespace winrt;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;
using namespace winrt::Windows::Graphics::DirectX::Direct3D11;
using ::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess;

enum class BorderAccess { Pending, Allowed, Denied, Unavailable };

// Ask once per process, even with concurrent sources or repeated backend switches.
// A consent dialog must never hold up a sampling worker. Until it resolves,
// sessions retain the normal Windows capture indicator.
std::shared_ptr<std::atomic<BorderAccess>> requestBorderAccess()
{
    using winrt::Windows::Foundation::AsyncStatus;
    using winrt::Windows::Security::Authorization::AppCapabilityAccess::AppCapabilityAccessStatus;
    auto state = std::make_shared<std::atomic<BorderAccess>>(BorderAccess::Pending);
    try {
        auto request = GraphicsCaptureAccess::RequestAccessAsync(GraphicsCaptureAccessKind::Borderless);
        request.Completed([state](const auto& operation, AsyncStatus status) noexcept {
            try {
                if (status == AsyncStatus::Completed) {
                    const auto permission = operation.GetResults();
                    state->store(permission == AppCapabilityAccessStatus::Allowed
                        ? BorderAccess::Allowed : BorderAccess::Denied);
                    return;
                }
            } catch (...) {}
            state->store(BorderAccess::Unavailable);
        });
    } catch (...) {
        state->store(BorderAccess::Unavailable);
    }
    return state;
}

QString configureCaptureBorder(const GraphicsCaptureSession& session, BorderAccess access)
{
    if (access == BorderAccess::Pending) { return QStringLiteral("等待无边框授权"); }
    if (access == BorderAccess::Denied) { return QStringLiteral("未获无边框权限"); }
    if (access == BorderAccess::Allowed) {
        try {
            if (const auto control = session.try_as<IGraphicsCaptureSession3>()) {
                control.IsBorderRequired(false);
                // Other apps can still require a border on this same window.
                if (!control.IsBorderRequired()) { return QStringLiteral("已请求隐藏边框"); }
            }
        } catch (...) {}
    }
    return QStringLiteral("系统捕获边框保留");
}

struct Device {
    com_ptr<ID3D11Device> gpu;
    com_ptr<ID3D11DeviceContext> context;

    Device()
    {
        check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
            gpu.put(), nullptr, context.put()));
        context.as<ID3D11Multithread>()->SetMultithreadProtected(TRUE);
    }

    IDirect3DDevice wrap() const
    {
        com_ptr<::IInspectable> object;
        check_hresult(CreateDirect3D11DeviceFromDXGIDevice(gpu.as<IDXGIDevice>().get(), object.put()));
        return object.as<IDirect3DDevice>();
    }
};

// WGC may exclude invisible resize borders. Only accept a frame whose origin
// can be determined from the actual physical window or client dimensions.
QRect clientInFrame(HWND hwnd, QSize size)
{
    RECT client{}, window{}, extended{};
    POINT origin{};
    if (IsIconic(hwnd) || !GetClientRect(hwnd, &client) || !ClientToScreen(hwnd, &origin)
        || !GetWindowRect(hwnd, &window)) { return {}; }
    const QSize dimensions(client.right, client.bottom);
    if (dimensions.isEmpty()) { return {}; }
    if (size == dimensions) { return QRect(QPoint{}, dimensions); }
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &extended, sizeof(extended)))) {
        extended = window;
    }
    for (const auto& bounds : {extended, window}) {
        if (size != QSize(bounds.right - bounds.left, bounds.bottom - bounds.top)) { continue; }
        const QRect mapped(origin.x - bounds.left, origin.y - bounds.top,
                           dimensions.width(), dimensions.height());
        if (QRect(QPoint{}, size).contains(mapped)) { return mapped; }
    }
    return {};
}

struct Tile {
    QRect area;
    com_ptr<ID3D11Texture2D> staging;
};

RegionFrame readTiles(Device& device, ID3D11Texture2D* texture, const QRect& client,
                      const QList<std::optional<QRect>>& regions)
{
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if (desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM
        || !QRect(0, 0, desc.Width, desc.Height).contains(client)) {
        return {{}, {}, QStringLiteral("纹理尺寸或格式不匹配")};
    }
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = desc.MiscFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MipLevels = desc.ArraySize = 1;
    desc.SampleDesc = {1, 0};
    const QRect bounds(QPoint{}, client.size());
    std::vector<Tile> copies;
    copies.reserve(regions.size());
    // Queue all copies from this same frame before waiting on the GPU.
    for (const auto& region : regions) {
        auto& copy = copies.emplace_back();
        copy.area = region.value_or(bounds).intersected(bounds);
        if (copy.area.isEmpty()) { continue; }
        const auto rect = copy.area.translated(client.topLeft());
        desc.Width = rect.width();
        desc.Height = rect.height();
        check_hresult(device.gpu->CreateTexture2D(&desc, nullptr, copy.staging.put()));
        const D3D11_BOX box{UINT(rect.x()), UINT(rect.y()), 0,
                            UINT(rect.right() + 1), UINT(rect.bottom() + 1), 1};
        device.context->CopySubresourceRegion(copy.staging.get(), 0, 0, 0, 0, texture, 0, &box);
    }
    RegionFrame result;
    result.clientSize = client.size();
    bool hasColor = false;
    bool hasPixels = false;
    for (const auto& copy : copies) {
        if (!copy.staging) { result.tiles.append(QImage{}); continue; }
        QImage image(copy.area.size(), QImage::Format_ARGB32);
        if (image.isNull()) { return {{}, {}, QStringLiteral("区域内存不足")}; }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check_hresult(device.context->Map(copy.staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
        const auto unmap = qScopeGuard([&] { device.context->Unmap(copy.staging.get(), 0); });
        hasPixels = true;
        for (int y = 0; y < image.height(); ++y) {
            const auto* row = static_cast<const uchar*>(mapped.pData) + size_t(y) * mapped.RowPitch;
            std::memcpy(image.scanLine(y), row, size_t(image.width()) * 4);
            if (!hasColor) {
                const auto* pixels = reinterpret_cast<const QRgb*>(image.constScanLine(y));
                for (int x = 0; x < image.width(); ++x) {
                    if (pixels[x] & 0x00ffffffu) { hasColor = true; break; }
                }
            }
        }
        // Rounded or masked window edges may be transparent in WGC while
        // PrintWindow still has the original client pixels.
        for (const auto point : {image.rect().topLeft(), image.rect().topRight(),
                                 image.rect().bottomLeft(), image.rect().bottomRight()}) {
            if (qAlpha(image.pixel(point)) != 255) {
                return {{}, {}, QStringLiteral("监测区域包含透明边缘")};
            }
        }
        result.tiles.append(std::move(image));
    }
    // A legitimate black region and an unavailable background surface can look
    // identical. Let the original backend decide instead of reporting a false zero.
    if (hasPixels && !hasColor) { return {{}, {}, QStringLiteral("监测画面全黑")}; }
    return result;
}

// Keep the MTA alive across worker calls. Destroy GPU resources before releasing
// it, outside thread-local teardown and the Windows loader lock.
struct CaptureResources {
    CO_MTA_USAGE_COOKIE cookie{};
    std::mutex mutex;
    std::shared_ptr<Device> device;

    CaptureResources() { check_hresult(CoIncrementMTAUsage(&cookie)); }
    ~CaptureResources() {
        device.reset();
        CoDecrementMTAUsage(cookie);
    }
    std::shared_ptr<Device> acquire() {
        std::lock_guard lock(mutex);
        if (!device || FAILED(device->gpu->GetDeviceRemovedReason())) {
            device = std::make_shared<Device>();
        }
        return device;
    }
};

RegionFrame capture(CaptureResources& resources, HWND hwnd, const QList<std::optional<QRect>>& regions)
{
    if (!IsWindow(hwnd) || IsIconic(hwnd)) { return {{}, {}, QStringLiteral("窗口不可用或已最小化")}; }
    if (!GraphicsCaptureSession::IsSupported()) { return {{}, {}, QStringLiteral("系统不支持 WGC")}; }
    static const auto borderAccess = requestBorderAccess();
    const auto owner = resources.acquire();
    auto& device = *owner;
    const auto factory = get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    GraphicsCaptureItem item{nullptr};
    check_hresult(factory->CreateForWindow(hwnd, guid_of<GraphicsCaptureItem>(), put_abi(item)));
    const auto size = item.Size();
    const QSize frameSize(size.Width, size.Height);
    const auto client = clientInFrame(hwnd, frameSize);
    if (client.isEmpty()) { return {{}, {}, QStringLiteral("无法定位客户区")}; }

    auto pool = Direct3D11CaptureFramePool::CreateFreeThreaded(
        device.wrap(), DirectXPixelFormat::B8G8R8A8UIntNormalized, 1, size);
    const auto closePool = qScopeGuard([&] { try { pool.Close(); } catch (...) {} });
    auto session = pool.CreateCaptureSession(item);
    const auto closeSession = qScopeGuard([&] { try { session.Close(); } catch (...) {} });
    session.IsCursorCaptureEnabled(false);
    const auto borderStatus = configureCaptureBorder(session, borderAccess->load());
    // The callback can still be finishing when the worker times out.
    const auto ready = std::make_shared<winrt::handle>(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!*ready) { throw_last_error(); }
    const auto subscription = pool.FrameArrived(auto_revoke,
        [ready](const auto&, const auto&) noexcept { SetEvent(ready->get()); });
    session.StartCapture();
    if (WaitForSingleObject(ready->get(), 180) != WAIT_OBJECT_0) {
        return {{}, {}, QStringLiteral("等待新画面超时")};
    }
    auto frame = pool.TryGetNextFrame();
    if (!frame) { return {{}, {}, QStringLiteral("未取得新画面")}; }
    const auto actual = frame.ContentSize();
    if (actual.Width != size.Width || actual.Height != size.Height
        || clientInFrame(hwnd, frameSize) != client) {
        return {{}, {}, QStringLiteral("窗口尺寸变化")};
    }
    auto access = frame.Surface().as<IDirect3DDxgiInterfaceAccess>();
    com_ptr<ID3D11Texture2D> texture;
    check_hresult(access->GetInterface(__uuidof(ID3D11Texture2D), texture.put_void()));
    auto result = readTiles(device, texture.get(), client, regions);
    result.borderStatus = borderStatus;
    return result;
}
} // namespace
#endif

RegionReader createGraphicsCaptureReader()
{
#ifdef _WIN32
    return [resources = std::make_shared<CaptureResources>()](
        std::uintptr_t hwnd, const QList<std::optional<QRect>>& regions) -> RegionFrame {
        try {
            const HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED);
            if (hr != RPC_E_CHANGED_MODE) { winrt::check_hresult(hr); }
            const auto apartment = qScopeGuard([hr] { if (SUCCEEDED(hr)) { RoUninitialize(); } });
            return capture(*resources, reinterpret_cast<HWND>(hwnd), regions);
        } catch (const winrt::hresult_error& e) {
            return {{}, {}, QStringLiteral("WGC 错误 0x%1").arg(quint32(e.code().value), 8, 16, QLatin1Char('0'))};
        }
    };
#else
    return {};
#endif
}
