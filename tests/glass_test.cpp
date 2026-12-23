// The step that turns drawn pixels into tinted glass.
#include "../src/editor/gpu_surface.h"
#include "../src/ui/glass.h"

#include <cstdio>
#include <vector>

using namespace mdpp::ui;
using Microsoft::WRL::ComPtr;

// The shader must do exactly the same. All 16 million colours are one large picture.
// Windows' own imitation of a graphics card runs it, so any PC can.
int DifferentOnGpu(COLORREF under, int percent) {
    constexpr UINT kSide = 4096;
    std::vector<std::uint32_t> colors(kSide * kSide);
    for (std::uint32_t i = 0; i < colors.size(); ++i) colors[i] = i;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))) return -1;
    CD3D11_TEXTURE2D_DESC shape(DXGI_FORMAT_B8G8R8A8_UNORM, kSide, kSide, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
    const D3D11_SUBRESOURCE_DATA data{colors.data(), kSide * sizeof(std::uint32_t), 0};
    ComPtr<ID3D11Texture2D> from, to, read;
    ComPtr<ID3D11ShaderResourceView> source;
    ComPtr<ID3D11RenderTargetView> target;
    mdpp::editor::TintPass pass;
    if (FAILED(device->CreateTexture2D(&shape, &data, &from)) || FAILED(device->CreateTexture2D(&shape, nullptr, &to)) || FAILED(device->CreateShaderResourceView(from.Get(), nullptr, &source)) ||
        FAILED(device->CreateRenderTargetView(to.Get(), nullptr, &target)) || !pass.Create(device.Get())) return -1;
    shape.Usage = D3D11_USAGE_STAGING;
    shape.BindFlags = 0;
    shape.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device->CreateTexture2D(&shape, nullptr, &read))) return -1;
    pass.Run(context.Get(), source.Get(), target.Get(), {kSide, kSide}, {under, percent});
    context->CopyResource(read.Get(), to.Get());
    D3D11_MAPPED_SUBRESOURCE seen{};
    if (FAILED(context->Map(read.Get(), 0, D3D11_MAP_READ, 0, &seen))) return -1;
    TintPixels(colors.data(), colors.size(), under, percent);
    int different = 0;
    for (UINT y = 0; y < kSide; ++y) {
        const auto* row = reinterpret_cast<const std::uint32_t*>(static_cast<const char*>(seen.pData) + static_cast<std::size_t>(y) * seen.RowPitch);
        for (UINT x = 0; x < kSide; ++x) different += row[x] != colors[static_cast<std::size_t>(y) * kSide + x];
    }
    context->Unmap(read.Get(), 0);
    return different;
}

int main() {
    int failures = 0;
    const auto check = [&](const char* name, bool good) {
        if (!good) ++failures, std::printf("FAIL %s\n", name);
    };
    const auto tint = [](std::uint32_t pixel, COLORREF under, int percent) {
        TintPixels(&pixel, 1, under, percent);
        return pixel;
    };
    const COLORREF dark = RGB(0x14, 0x18, 0x21), white = RGB(255, 255, 255);
    check("clear background vanishes", tint(0x141821, dark, 0) == 0);
    check("solid keeps the colour", tint(0x141821, dark, 100) == 0xFF141821);
    check("light mode is stained white", tint(0xFFFFFF, white, 60) == 0x99999999);
    check("text stays solid on clear glass", tint(0x000000, white, 0) == 0xFF000000 && tint(0xEEF3FA, dark, 0) == 0xFFEEF3FA);
    bool valid = true, rising = true;
    for (int percent = 0; percent <= 100; percent += 5) {
        for (std::uint32_t grey = 0; grey < 256; ++grey) {
            const std::uint32_t out = tint(grey << 16 | (255 - grey) << 8 | 0x40, dark, percent), alpha = out >> 24;
            valid &= (out >> 16 & 0xFF) <= alpha && (out >> 8 & 0xFF) <= alpha && (out & 0xFF) <= alpha; // Windows needs this.
            rising &= percent == 0 || alpha >= tint(grey << 16 | (255 - grey) << 8 | 0x40, dark, percent - 5) >> 24;
        }
    }
    check("never brighter than its alpha", valid);
    check("more tint is never clearer", rising);
    std::uint32_t row[] = {0x141821, 0x141821, 0xFFFFFF, 0x141821};
    TintPixels(row, 4, dark, 0);
    check("a row", row[0] == 0 && row[1] == 0 && row[2] >> 24 == 255 && row[3] == 0);
    for (const auto& [under, percent] : {std::pair{dark, 0}, {dark, 60}, {white, 35}, {white, 100}, {RGB(1, 200, 90), 77}}) {
        const int different = DifferentOnGpu(under, percent);
        if (different != 0) std::printf("%d of 16777216 colours differ on the graphics card, tint %d\n", different, percent);
        check("the shader does the same", different == 0);
    }
    std::puts(failures ? "" : "All passed");
    return failures;
}
