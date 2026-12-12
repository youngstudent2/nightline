#pragma once
#include "Upscaler.h"
#include "UpscaleMath.h"
#include <dxgi1_6.h>
#include <memory>
#include <ostream>

namespace ww {
// The rest of the renderer only sees native D3D types. The backend owns the loaded module
// until every COM interface whose vtable lives in the interposer has been released.
class StreamlineBackend : public Upscaler {
public:
    static std::unique_ptr<StreamlineBackend> Open(const std::filesystem::path& dir, std::ostream& log);
    virtual bool Bind(ID3D12Device* device, bool requestFg, RenderCapabilities& caps) = 0;
    virtual void CreateQueue(ID3D12Device* device, IDXGIFactory6* factory, const D3D12_COMMAND_QUEUE_DESC& desc,
                             ID3D12CommandQueue** nativeQueue) = 0;
    virtual HRESULT CreateSwapchain(HWND window, const DXGI_SWAP_CHAIN_DESC1& desc, IDXGISwapChain1** chain) = 0;
    virtual void SetReflex(ReflexMode mode) = 0;
    virtual std::string LatencySummary() = 0;
    virtual void BeginFrame() = 0;
    virtual void EndSimulation() = 0;
    virtual void BeginSubmit() = 0;
    virtual void BeginPresent() = 0;
    virtual void EndPresent() = 0;
    virtual void Constants(const FrameConstants& c) = 0;
    virtual bool ConfigureDlss(UpscaleQuality quality, UINT width, UINT height) = 0;
    virtual RenderResolution DlssSize(RenderResolution proposed, bool dynamic) const = 0;
    virtual void FreeDlss() = 0;
    virtual void SetFrameGeneration(bool enabled, bool dynamic, UINT width, UINT height) = 0;
    virtual void TagPresentation(const UpscaleFrame& frame, ID3D12Resource* hudless, D3D12_RESOURCE_STATES state) = 0;
    virtual void FreeFrameGeneration() = 0;
    virtual void Shutdown() = 0;
};
}
