// The editor's text on glass, drawn and tinted by the graphics card. Scintilla draws into a
// texture that keeps its content; a shader turns the page colour see-through on the way to
// the screen. EditorView does the same on the processor where this is not to be had.
#pragma once

#include <windows.h>

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include "glass_look.h"

namespace mdpp::editor {

// The shader alone, from one texture to another of the same size.
class TintPass {
public:
    bool Create(ID3D11Device* device);
    void Run(ID3D11DeviceContext* context, ID3D11ShaderResourceView* from, ID3D11RenderTargetView* to, SIZE size, const Glass& glass) const;

private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> settings_;
};

class GpuSurface {
public:
    // Makes drawing go to the texture and shows it over the window's own content. False if
    // this PC cannot do it, or only by imitating a graphics card.
    bool Create(HWND window, ID3D11Device* device, ID2D1DeviceContext* drawing, SIZE size);
    bool Resize(SIZE size); // Empty afterwards, so draw everything.
    SIZE Size() const { return size_; }
    bool Show(const Glass& glass); // False if the graphics card is gone.

private:
    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;
    bool MakeTextures(SIZE size);

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<ID2D1DeviceContext> drawing_;
    ComPtr<IDXGISwapChain1> screen_;
    ComPtr<IDCompositionDevice> composition_;
    ComPtr<IDCompositionTarget> target_;
    ComPtr<IDCompositionVisual> visual_;
    ComPtr<ID3D11ShaderResourceView> text_;
    TintPass tint_;
    SIZE size_{};
};

} // namespace mdpp::editor
