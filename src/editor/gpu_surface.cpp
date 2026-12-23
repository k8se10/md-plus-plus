#include "gpu_surface.h"

#include <algorithm>

#include "gpu_tint.h"   // Made from the .hlsl files by the build.
#include "gpu_vertex.h"

namespace mdpp::editor {
namespace {

constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
constexpr UINT kBuffers = 2;

struct Settings { // As in gpu_tint.hlsl.
    int red, green, blue, least;
};

} // namespace

bool TintPass::Create(ID3D11Device* device) {
    const CD3D11_BUFFER_DESC settings(sizeof(Settings), D3D11_BIND_CONSTANT_BUFFER);
    return SUCCEEDED(device->CreateVertexShader(kVertexShader, sizeof kVertexShader, nullptr, &vertex_)) &&
           SUCCEEDED(device->CreatePixelShader(kTintShader, sizeof kTintShader, nullptr, &pixel_)) && SUCCEEDED(device->CreateBuffer(&settings, nullptr, &settings_));
}

void TintPass::Run(ID3D11DeviceContext* context, ID3D11ShaderResourceView* from, ID3D11RenderTargetView* to, SIZE size, const Glass& glass) const {
    const Settings settings{GetRValue(glass.page), GetGValue(glass.page), GetBValue(glass.page), std::clamp(glass.tint, 0, 100) * 255 / 100};
    context->UpdateSubresource(settings_.Get(), 0, nullptr, &settings, 0, 0);
    const D3D11_VIEWPORT all{0, 0, static_cast<float>(size.cx), static_cast<float>(size.cy), 0, 1};
    context->RSSetViewports(1, &all);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertex_.Get(), nullptr, 0);
    context->PSSetShader(pixel_.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, settings_.GetAddressOf());
    context->PSSetShaderResources(0, 1, &from);
    context->OMSetRenderTargets(1, &to, nullptr);
    context->Draw(3, 0);
    context->ClearState(); // Direct2D draws into the texture next.
}

bool GpuSurface::Create(HWND window, ID3D11Device* device, ID2D1DeviceContext* drawing, SIZE size) {
    *this = {};
    device_ = device;
    device->GetImmediateContext(&context_);
    drawing_ = drawing;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIAdapter1> adapter1;
    ComPtr<IDXGIFactory2> factory;
    DXGI_ADAPTER_DESC1 about{};
    if (FAILED(device_.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) || FAILED(adapter.As(&adapter1)) || FAILED(adapter1->GetDesc1(&about))) return false;
    if (about.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) return false; // Slower than doing it ourselves.
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(&factory))) || !tint_.Create(device)) return false;
    DXGI_SWAP_CHAIN_DESC1 chain{};
    chain.Width = static_cast<UINT>(size.cx);
    chain.Height = static_cast<UINT>(size.cy);
    chain.Format = kFormat;
    chain.SampleDesc.Count = 1;
    chain.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    chain.BufferCount = kBuffers;
    chain.Scaling = DXGI_SCALING_STRETCH; // The only one allowed here. The sizes are always the same.
    chain.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    chain.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    return SUCCEEDED(factory->CreateSwapChainForComposition(device, &chain, nullptr, &screen_)) && MakeTextures(size) &&
           SUCCEEDED(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&composition_))) && SUCCEEDED(composition_->CreateTargetForHwnd(window, FALSE, &target_)) &&
           SUCCEEDED(composition_->CreateVisual(&visual_)) && SUCCEEDED(visual_->SetContent(screen_.Get())) && SUCCEEDED(target_->SetRoot(visual_.Get())) &&
           SUCCEEDED(composition_->Commit());
}

bool GpuSurface::MakeTextures(SIZE size) {
    const CD3D11_TEXTURE2D_DESC shape(kFormat, static_cast<UINT>(size.cx), static_cast<UINT>(size.cy), 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<IDXGISurface> surface;
    ComPtr<ID2D1Bitmap1> bitmap;
    const D2D1_BITMAP_PROPERTIES1 properties{{kFormat, D2D1_ALPHA_MODE_IGNORE}, USER_DEFAULT_SCREEN_DPI, USER_DEFAULT_SCREEN_DPI, D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, nullptr};
    drawing_->SetTarget(nullptr);
    if (FAILED(device_->CreateTexture2D(&shape, nullptr, &texture)) || FAILED(texture.As(&surface)) || FAILED(drawing_->CreateBitmapFromDxgiSurface(surface.Get(), &properties, &bitmap)) ||
        FAILED(device_->CreateShaderResourceView(texture.Get(), nullptr, text_.ReleaseAndGetAddressOf()))) {
        return false;
    }
    drawing_->SetTarget(bitmap.Get());
    size_ = size;
    return true;
}

bool GpuSurface::Resize(SIZE size) {
    return SUCCEEDED(screen_->ResizeBuffers(0, static_cast<UINT>(size.cx), static_cast<UINT>(size.cy), DXGI_FORMAT_UNKNOWN, 0)) && MakeTextures(size);
}

bool GpuSurface::Show(const Glass& glass) {
    ComPtr<ID3D11Texture2D> back;
    ComPtr<ID3D11RenderTargetView> to;
    if (FAILED(screen_->GetBuffer(0, IID_PPV_ARGS(&back))) || FAILED(device_->CreateRenderTargetView(back.Get(), nullptr, &to))) return false;
    tint_.Run(context_.Get(), text_.Get(), to.Get(), size_, glass);
    // Without waiting for the screen: the next key would wait too.
    return SUCCEEDED(screen_->Present(0, 0));
}

} // namespace mdpp::editor
