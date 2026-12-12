#include "DxContext.h"
#include <bit>
#include "StreamlineBackend.h"
#include "Fsr3Upscaler.h"
#include "TextureUtil.h"
#include "StructuredBuffer.h"
#include "../world/SceneLight.h"
#include "UpscaleMath.h"
#include "../core/Screenshot.h"
#include <algorithm>
#include <DirectXPackedVector.h>
#include <chrono>
#include <cstring>
#include <cwctype>
#include <numeric>
#include <string>
#include <vector>

// The loader resolves the runtime relative to the executable, including capture tools.
extern "C" {
__declspec(dllexport) extern const UINT D3D12SDKVersion = D3D12_SDK_VERSION;
__declspec(dllexport) extern const char* D3D12SDKPath = ".\\D3D12\\";
}

namespace ww {
using Microsoft::WRL::ComPtr;
namespace {
constexpr auto ShaderRead = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                            D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
constexpr auto DepthShaderRead = D3D12_RESOURCE_STATE_DEPTH_READ | ShaderRead;
// Opaque lighting skips background depth. The water prepass uses alpha zero for dry pixels.
constexpr float NormalClear[4]{};
constexpr float CityRoughClear[4]{1.0f, 0.0f, 0.0f, 0.0f};
constexpr float VelocityClear[4]{-100.0f, -100.0f, 0.0f, 0.0f};

D3D12_HEAP_PROPERTIES Heap(D3D12_HEAP_TYPE type) {
    return {type, D3D12_CPU_PAGE_PROPERTY_UNKNOWN, D3D12_MEMORY_POOL_UNKNOWN, 1, 1};
}

D3D12_RESOURCE_DESC Buffer(UINT64 bytes, D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE) {
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags = flags;
    return desc;
}

D3D12_RESOURCE_DESC Texture(UINT width, UINT height, DXGI_FORMAT format, D3D12_RESOURCE_FLAGS flags) {
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = width;
    desc.Height = height;
    desc.DepthOrArraySize = desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Flags = flags;
    return desc;
}

void Transition(ID3D12GraphicsCommandList* commands, ID3D12Resource* resource,
                D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
    commands->ResourceBarrier(1, &barrier);
}

bool IsPhysical(const DXGI_ADAPTER_DESC3& desc) {
    if (desc.Flags & (DXGI_ADAPTER_FLAG3_SOFTWARE | DXGI_ADAPTER_FLAG3_REMOTE)) return false;
    std::wstring name = desc.Description;
    std::transform(name.begin(), name.end(), name.begin(), [](wchar_t c) {
        return static_cast<wchar_t>(std::towlower(c));
    });
    return name.find(L"virtual") == std::wstring::npos &&
           name.find(L"basic render") == std::wstring::npos && desc.VendorId != 0;
}

// Read the actual FP16 texture for debug captures. The ordinary frame and profiling paths do no readback.
struct MotionCapture {
    Screenshot::BackbufferReadback velocity, depth, witchMask;

    void Record(ID3D12Device& device, ID3D12GraphicsCommandList& commands, ID3D12Resource* vectors,
                ID3D12Resource* z, ID3D12Resource* mask) {
        const auto copy = [&](ID3D12Resource* texture) {
            Transition(&commands, texture, ShaderRead, D3D12_RESOURCE_STATE_COPY_SOURCE);
            auto result = Screenshot::RecordBackbufferCopy(device, commands, *texture);
            Transition(&commands, texture, D3D12_RESOURCE_STATE_COPY_SOURCE, ShaderRead);
            return result;
        };
        velocity = copy(vectors);
        depth = copy(z);
        witchMask = copy(mask);
    }

    void Report(UINT width, UINT height, std::ostream& log) const {
        const auto map = [](const Screenshot::BackbufferReadback& readback) {
            void* mapped = nullptr;
            D3D12_RANGE range{0, readback.bytes};
            CheckHr(readback.buffer->Map(0, &range, &mapped), "Map motion capture");
            return static_cast<const BYTE*>(mapped) + readback.layout.Offset;
        };
        const BYTE* vectors = map(velocity), *depths = map(depth), *masks = map(witchMask);
        struct Region { UINT count = 0, moving = 0; float maxUv = 0; };
        Region sky, witch, scene;
        UINT invalid = 0;
        for (UINT y = 0; y < height; ++y) {
            const auto* row = reinterpret_cast<const uint16_t*>(vectors + size_t{y} * velocity.layout.Footprint.RowPitch);
            const auto* z = reinterpret_cast<const float*>(depths + size_t{y} * depth.layout.Footprint.RowPitch);
            const auto* mask = masks + size_t{y} * witchMask.layout.Footprint.RowPitch;
            for (UINT x = 0; x < width; ++x) {
                auto& region = mask[x] ? witch : z[x] == 0 ? sky : scene;
                ++region.count;
                const float vx = PackedVector::XMConvertHalfToFloat(row[2*x]);
                const float vy = PackedVector::XMConvertHalfToFloat(row[2*x+1]);
                if (!std::isfinite(vx) || !std::isfinite(vy) || std::max(std::abs(vx),std::abs(vy)) > 1) {
                    ++invalid;
                    continue;
                }
                const float magnitude = std::sqrt(vx*vx + vy*vy);
                if (magnitude > 1e-6f) ++region.moving;
                region.maxUv = std::max(region.maxUv, magnitude);
            }
        }
        constexpr D3D12_RANGE noWrites{};
        for (const auto* rb : {&velocity, &depth, &witchMask}) rb->buffer->Unmap(0, &noWrites);
        log << std::format("Motion capture: {} pixels, {} invalid; moving/total (max UV) ", width*height, invalid)
            << std::format("sky {}/{} ({:.6f}), witch {}/{} ({:.6f}), scene {}/{} ({:.6f})\n",
                sky.moving, sky.count, sky.maxUv, witch.moving, witch.count, witch.maxUv,
                scene.moving, scene.count, scene.maxUv);
        if (invalid) throw std::runtime_error("Invalid motion vectors in debug capture");
    }
};

class TaauUpscaler final : public Upscaler {
public:
    explicit TaauUpscaler(ComPtr<ID3D12PipelineState> pipeline) : pipeline_(std::move(pipeline)) {}
    RenderSlot Record(const UpscaleFrame& frame) override {
        auto* cmd = frame.commands;
        Transition(cmd, frame.currentHistory, ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        const UINT args[]{frame.previousSrv, frame.currentUav};
        cmd->SetComputeRoot32BitConstants(DxContext::PassConstants, 2, args, 0);
        cmd->SetPipelineState(pipeline_.Get());
        cmd->SetComputeRootDescriptorTable(DxContext::Samplers, frame.samplerHeap->GetGPUDescriptorHandleForHeapStart());
        cmd->Dispatch((static_cast<UINT>(frame.constants.displayMetrics.x) + 7) / 8,
                      (static_cast<UINT>(frame.constants.displayMetrics.y) + 7) / 8, 1);
        Transition(cmd, frame.currentHistory, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
        return frame.currentSrv;
    }
private:
    ComPtr<ID3D12PipelineState> pipeline_;
};
}

DxContext::DxContext(HWND window, UINT width, UINT height, bool debugLayer,
                     const std::filesystem::path& executableDirectory, std::ostream& log,
                     std::unique_ptr<ScenePass> scene, bool gpuTiming, bool allowDxr, bool allowTaa, bool vsync, HdrMode hdrMode,
                     UpscalerMode mode, UpscaleQuality quality, ReflexMode reflex, bool requestFg, bool automatedCapture, bool asyncQueues)
    : log_(log), shaders_(executableDirectory), psoCache_(log), displayWidth_(width), displayHeight_(height),
      vsync_(vsync), profileGpu_(gpuTiming), scene_(std::move(scene)) {
    streamline_ = StreamlineBackend::Open(executableDirectory, log_);
    struct StartupGuard {
        std::unique_ptr<StreamlineBackend>& backend;
        bool armed = true;
        ~StartupGuard() { if (armed && backend) backend->Shutdown(); }
    } startup{streamline_};
    if (debugLayer) {
        ComPtr<ID3D12Debug> debug;
        CheckHr(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)), "Enable D3D12 debug layer (Windows Graphics Tools)");
        debug->EnableDebugLayer();
        log_ << "D3D12 debug layer enabled\n";
    }
    CheckHr(CreateDXGIFactory2(debugLayer ? DXGI_CREATE_FACTORY_DEBUG : 0, IID_PPV_ARGS(&factory_)),
            "Create DXGI factory");
    SelectDevice(allowDxr);
    D3D12_FEATURE_DATA_D3D12_OPTIONS12 options12{};
    const bool enhanced = SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12,
        &options12,sizeof(options12))) && options12.EnhancedBarriersSupported;
    log_ << "Enhanced Barriers: " << (enhanced ? "supported" : "unavailable") << " (D3D12_OPTIONS12), batched legacy transitions\n";
    asyncQueuesEnabled_ = asyncQueues;
    if (asyncQueuesEnabled_) {
        copyQueue_.Create(device_.Get(),D3D12_COMMAND_LIST_TYPE_COPY,L"World streaming copy");
        computeQueue_.Create(device_.Get(),D3D12_COMMAND_LIST_TYPE_COMPUTE,L"Independent frame compute");
    }
    log_ << "Async queues: " << (asyncQueues ? "compute + copy" : "disabled") << '\n';
    capabilities_.vrsTier2Supported = vrsTier2Supported_;
    if (streamline_ && !streamline_->Bind(device_.Get(), requestFg && !automatedCapture, capabilities_))
        streamline_.reset();
    SetReflexMode(reflex);
    fsr_ = Fsr3Upscaler::Open(executableDirectory, device_.Get(), log_);
    capabilities_.fsr3Supported = bool(fsr_);
    SetUpscalerConfig(allowTaa ? mode : UpscalerMode::Off, quality);
    DetectHdr(window, hdrMode);
    if (debugLayer) {
        CheckHr(device_.As(&infoQueue_), "Get D3D12 validation queue");
        CheckHr(infoQueue_->SetMessageCountLimit(100000), "Set validation message limit");
    }

    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (streamline_) streamline_->CreateQueue(device_.Get(), factory_.Get(), queueDesc, queue_.GetAddressOf());
    else CheckHr(device_->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue_)), "Create graphics queue");
    BOOL tearing = FALSE;
    allowTearing_ = SUCCEEDED(factory_->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,
                                                            &tearing, sizeof(tearing))) && tearing;
    swapChainFlags_ = capabilities_.dlssFgActive ? 0u : DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (allowTearing_) swapChainFlags_ |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    DXGI_SWAP_CHAIN_DESC1 swapDesc{};
    swapDesc.Width = displayWidth_;
    swapDesc.Height = displayHeight_;
    swapDesc.Format = backbufferFormat_;
    swapDesc.SampleDesc.Count = 1;
    swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapDesc.BufferCount = BufferCount;
    swapDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    swapDesc.Flags = swapChainFlags_;
    ComPtr<IDXGISwapChain1> swapchain;
    if (streamline_) CheckHr(streamline_->CreateSwapchain(window, swapDesc, &swapchain), "Create Streamline swap chain");
    else CheckHr(factory_->CreateSwapChainForHwnd(queue_.Get(), window, &swapDesc, nullptr, nullptr,
                                             &swapchain), "Create swap chain");
    CheckHr(swapchain.As(&swapchain_), "Get swap chain 3");
    const UINT maxFrameLatency = vsync_ ? 1u : 2u;
    if (!capabilities_.dlssFgActive) {
        CheckHr(swapchain_->SetMaximumFrameLatency(maxFrameLatency), "Set swap chain frame latency");
        frameLatencyWaitable_.Attach(swapchain_->GetFrameLatencyWaitableObject());
    }
    CheckHr(factory_->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER), "Set DXGI window association");
    log_ << "Presentation: VSync " << (vsync_ ? "on" : "off")
         << ", tearing " << (!vsync_ && allowTearing_ ? "enabled" : "disabled")
         << ", waitable swap chain " << (frameLatencyWaitable_.IsValid() ? "active" : "unavailable")
         << (capabilities_.dlssFgActive ? ", Reflex pacing" : std::format(", maximum frame latency {}", maxFrameLatency)) << '\n';
    CheckHr(swapchain_->SetColorSpace1(hdrActive_ ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 :
                                      DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709), "Set presentation color space");
    log_ << "Presentation: " << (hdrActive_ ? std::format("HDR10 active (peak {:.0f} nits)", hdrMaxNits_) :
                                              std::string("SDR sRGB")) << '\n';
    for (auto& frame : frames_) {
        CheckHr(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                IID_PPV_ARGS(&frame.allocator)), "Create frame allocator");
    }
    CheckHr(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frames_[0].allocator.Get(),
                                       nullptr, IID_PPV_ARGS(&commands_)), "Create graphics command list");
    if (vrsTier2Supported_) CheckHr(commands_.As(&commands5_), "Get VRS command list");
    if (dxrEnabled_) CheckHr(commands_.As(&commands4_), "Get DXR graphics command list");
    CheckHr(commands_->Close(), "Close initial command list");
    if (asyncQueuesEnabled_) {
        for (auto* list : {std::addressof(graphicsRelease_), std::addressof(graphicsAcquire_),std::addressof(graphicsShading_)}) {
            CheckHr(device_->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,frames_[0].allocator.Get(),
                    nullptr,IID_PPV_ARGS(list->GetAddressOf())),"Create graphics handoff list");
            CheckHr((*list)->Close(),"Close graphics handoff list");
        }
        graphicsPrepass_=commands_;
        prepassVrs_=commands5_;
        if (vrsTier2Supported_) CheckHr(graphicsShading_.As(&shadingVrs_),"Get shading VRS command list");
        CheckHr(device_->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&graphicsReadyFence_)),"Create graphics-ready fence");
    }
    const D3D12_INDIRECT_ARGUMENT_DESC drawArgument{D3D12_INDIRECT_ARGUMENT_TYPE_DRAW};
    const D3D12_COMMAND_SIGNATURE_DESC drawSignature{sizeof(D3D12_DRAW_ARGUMENTS), 1, &drawArgument, 0};
    CheckHr(device_->CreateCommandSignature(&drawSignature, nullptr, IID_PPV_ARGS(&drawIndirect_)),
            "Create indirect draw signature");
    CheckHr(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)), "Create frame fence");
    fenceEvent_.Attach(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!fenceEvent_.IsValid()) CheckHr(HRESULT_FROM_WIN32(GetLastError()), "Create fence event");
    if (gpuTiming || upscaleQuality_ == UpscaleQuality::Dynamic) CreateTimingResources();

    const D3D12_DESCRIPTOR_HEAP_DESC resources{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
                                               RenderSlotCapacity, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    const D3D12_DESCRIPTOR_HEAP_DESC rtv{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, BufferCount + 7,
                                        D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    const D3D12_DESCRIPTOR_HEAP_DESC dsv{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 2,
                                        D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    const D3D12_DESCRIPTOR_HEAP_DESC samplersDesc{D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER,
                                                  3, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    CheckHr(device_->CreateDescriptorHeap(&resources, IID_PPV_ARGS(&resourceHeap_)), "Create shader-visible heap");
    CheckHr(device_->CreateDescriptorHeap(&samplersDesc, IID_PPV_ARGS(&samplerHeap_)), "Create sampler heap");
    CheckHr(device_->CreateDescriptorHeap(&rtv, IID_PPV_ARGS(&rtvHeap_)), "Create RTV heap");
    CheckHr(device_->CreateDescriptorHeap(&dsv, IID_PPV_ARGS(&dsvHeap_)), "Create DSV heap");
    resourceStride_ = device_->GetDescriptorHandleIncrementSize(resources.Type);
    rtvStride_ = device_->GetDescriptorHandleIncrementSize(rtv.Type);
    dsvStride_ = device_->GetDescriptorHandleIncrementSize(dsv.Type);
    {
        const UINT samplerStride = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
        auto handle = samplerHeap_->GetCPUDescriptorHandleForHeapStart();
        D3D12_SAMPLER_DESC linearClamp{};
        linearClamp.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        linearClamp.AddressU = linearClamp.AddressV = linearClamp.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        linearClamp.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        linearClamp.MaxLOD = D3D12_FLOAT32_MAX;
        device_->CreateSampler(&linearClamp, handle);
        handle.ptr += samplerStride;
        D3D12_SAMPLER_DESC anisoWrap = linearClamp;
        anisoWrap.Filter = D3D12_FILTER_ANISOTROPIC;
        anisoWrap.AddressU = anisoWrap.AddressV = anisoWrap.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        anisoWrap.MaxAnisotropy = 4;
        device_->CreateSampler(&anisoWrap, handle);
        handle.ptr += samplerStride;
        D3D12_SAMPLER_DESC linearWrap = linearClamp;
        linearWrap.AddressU = linearWrap.AddressV = linearWrap.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        device_->CreateSampler(&linearWrap, handle);
    }

    const auto macro = GenerateCloudMacroR16(512);
    cloudMacro_ = UploadTexture2D(512, 512, DXGI_FORMAT_R16_UNORM, 2, std::as_bytes(std::span{macro}),
                                  SRV_CloudMacro, L"Cloud macro LUT");
    const auto noise = GenerateNoiseLutRGBA8();
    noiseLut_ = UploadTexture2D(256, 256, DXGI_FORMAT_R8G8B8A8_UNORM, 4, std::as_bytes(std::span{noise}),
                                SRV_NoiseLut, L"Noise and gradient LUT");
    constexpr GradingLutPreset presets[]{GradingLutPreset::Day, GradingLutPreset::Twilight, GradingLutPreset::Night};
    for (UINT i = 0; i < gradingLuts_.size(); ++i) {
        const auto lut = GenerateGradingLut32RGBA8(presets[i]);
        const auto slot = static_cast<RenderSlot>(SRV_GradingLutDay + i);
        gradingLuts_[i] = UploadTexture3D(32, DXGI_FORMAT_R8G8B8A8_UNORM, 4, std::as_bytes(std::span{lut}),
                                          slot, L"Film grading LUT");
    }
    // The second bank describes the old toroidal origins during the bounce trace.
    constants_ = CreateUploadBuffer(2 * BufferCount * sizeof(FrameConstants));
    CreateLightingResources();
    CreateAtmosphereResources();
    CreateTargets();
    CreateRootSignature();
    if (!ReloadShaders()) throw std::runtime_error("Initial shader compilation failed");
    void* mapping = nullptr;
    constexpr D3D12_RANGE noRead{0, 0};
    CheckHr(constants_->Map(0, &noRead, &mapping), "Map frame constant buffer");
    mappedConstants_ = static_cast<std::byte*>(mapping);
    if (scene_) scene_->Resize(*this);
    startup.armed = false;
}

DxContext::~DxContext() {
    try {
        WaitForGpu();
        if (streamline_) {
            streamline_->FreeDlss();
            streamline_->FreeFrameGeneration();
        }
    } catch (const std::exception& error) {
        log_ << "GPU shutdown: " << error.what() << '\n';
    }
    fsr_.reset();
    if (streamline_) streamline_->Shutdown();
    if (mappedConstants_) constants_->Unmap(0, nullptr);
}

void DxContext::DetectHdr(HWND window, HdrMode mode) {
    const HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    ComPtr<IDXGIAdapter1> adapter;
    CheckHr(factory_->EnumAdapterByLuid(device_->GetAdapterLuid(), IID_PPV_ARGS(&adapter)), "Find display adapter");
    DXGI_OUTPUT_DESC1 selected{};
    for (UINT i = 0;; ++i) {
        ComPtr<IDXGIOutput> output;
        HRESULT hr = adapter->EnumOutputs(i, &output);
        if (hr == DXGI_ERROR_NOT_FOUND) break;
        CheckHr(hr, "Enumerate display outputs");
        ComPtr<IDXGIOutput6> output6;
        DXGI_OUTPUT_DESC1 desc{};
        if (FAILED(output.As(&output6)) || FAILED(output6->GetDesc1(&desc))) continue;
        if (i == 0 || desc.Monitor == monitor) selected = desc;
        if (desc.Monitor == monitor) break;
    }
    hdrDisplaySupported_ = selected.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
    hdrMaxNits_ = selected.MaxLuminance > 0 ? std::clamp(selected.MaxLuminance, 400.0f, 2000.0f) : 800.0f;
    hdrActive_ = mode != HdrMode::ForceOff && hdrDisplaySupported_;
    if (mode == HdrMode::ForceOn && !hdrDisplaySupported_)
        log_ << "HDR10 requested but current output is SDR; falling back to SDR sRGB\n";
    backbufferFormat_ = hdrActive_ ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
}

void DxContext::SelectDevice(bool allowDxr) {
    DXGI_ADAPTER_DESC3 chosen{};
    for (UINT index = 0;; ++index) {
        ComPtr<IDXGIAdapter4> adapter;
        const HRESULT next = factory_->EnumAdapterByGpuPreference(index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                                 IID_PPV_ARGS(&adapter));
        if (next == DXGI_ERROR_NOT_FOUND) break;
        CheckHr(next, "Enumerate high-performance DXGI adapters");
        DXGI_ADAPTER_DESC3 desc{};
        CheckHr(adapter->GetDesc3(&desc), "Read adapter description");
        if (!IsPhysical(desc)) {
            log_ << "Skipped adapter: " << Utf8(desc.Description) << '\n';
            continue;
        }
        ComPtr<ID3D12Device> candidate;
        if (FAILED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&candidate)))) continue;
        D3D12_FEATURE_DATA_SHADER_MODEL shaderModel{D3D_SHADER_MODEL_6_6};
        if (FAILED(candidate->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &shaderModel, sizeof(shaderModel))) ||
            shaderModel.HighestShaderModel < D3D_SHADER_MODEL_6_6) continue;
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
        if (FAILED(candidate->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options, sizeof(options)))) {
            options.RaytracingTier = D3D12_RAYTRACING_TIER_NOT_SUPPORTED;
        }
        ComPtr<ID3D12Device5> raytracingDevice;
        candidate.As(&raytracingDevice);
        const bool dxr = raytracingDevice && options.RaytracingTier >= D3D12_RAYTRACING_TIER_1_1;
        const bool betterTier = dxr && !dxrEnabled_;
        const bool moreVram = dxr == dxrEnabled_ && desc.DedicatedVideoMemory > chosen.DedicatedVideoMemory;
        if (!device_ || betterTier || moreVram) {
            chosen = desc;
            raytracingTier_ = options.RaytracingTier;
            device_ = std::move(candidate);
            device5_ = std::move(raytracingDevice);
            dxrEnabled_ = dxr;
        }
    }
    if (!device_) throw std::runtime_error("No physical DX12 adapter supports Shader Model 6.6");
    D3D12_FEATURE_DATA_D3D12_OPTIONS6 options6{};
    vrsTier2Supported_ = SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS6, &options6, sizeof(options6)))
        && options6.VariableShadingRateTier >= D3D12_VARIABLE_SHADING_RATE_TIER_2 && options6.ShadingRateImageTileSize > 0;
    if (vrsTier2Supported_) {
        vrsTileSize_ = options6.ShadingRateImageTileSize;
        log_ << std::format("VRS Tier 2: supported (tile {}x{})\n", vrsTileSize_, vrsTileSize_);
    } else log_ << "VRS Tier 2: unavailable\n";
    psoCache_.Initialize(device_.Get(), chosen, shaders_.Root().parent_path() / L"cache");
    D3D12_FEATURE_DATA_FORMAT_SUPPORT hdr{DXGI_FORMAT_R11G11B10_FLOAT};
    constexpr auto required = D3D12_FORMAT_SUPPORT1_RENDER_TARGET | D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE |
                              D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW;
    if (SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &hdr, sizeof(hdr))) &&
        (hdr.Support1 & required) == required && (hdr.Support2 & D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE)) {
        sceneColorFormat_ = hdr.Format;
    }
    log_ << "Selected adapter: " << Utf8(chosen.Description) << '\n'
         << "Dedicated VRAM: " << (chosen.DedicatedVideoMemory / (1024 * 1024)) << " MiB\n"
         << "HDR scene format: " << (sceneColorFormat_ == hdr.Format ? "R11G11B10_FLOAT" : "R16G16B16A16_FLOAT") << '\n';
#if D3D12_SDK_VERSION >= 619
    ommSupported_ = raytracingTier_ >= D3D12_RAYTRACING_TIER_1_2;
    if (allowDxr && ommSupported_) {
        D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_9};
        ommTraversalEnabled_ = SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &model, sizeof(model))) &&
                               model.HighestShaderModel >= D3D_SHADER_MODEL_6_9;
        if (!ommTraversalEnabled_) log_ << "SM 6.9 query unavailable; using non-opaque alpha tests\n";
    }
#endif
    if (!allowDxr) {
        dxrEnabled_ = false;
        log_ << "DXR disabled in startup settings; raster path active\n";
    } else if (dxrEnabled_) {
        log_ << (ommSupported_ ? "DXR Tier 1.2 (OMM Supported)\n" : "DXR Tier 1.1 (Non-Opaque Alpha-Test fallback)\n");
    } else {
        log_ << "DXR Tier 1.1 Unsupported (reported tier 0x" << std::hex << static_cast<unsigned>(raytracingTier_)
             << std::dec << "); raster path active\n";
    }
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::CpuSlot(RenderSlot slot) const {
    return HeapSlot(resourceHeap_.Get(), slot);
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::HeapSlot(ID3D12DescriptorHeap* heap, RenderSlot slot) const {
    auto handle = heap->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += static_cast<SIZE_T>(slot) * resourceStride_;
    return handle;
}

D3D12_GPU_DESCRIPTOR_HANDLE DxContext::GpuSlot(RenderSlot slot) const {
    auto handle = resourceHeap_->GetGPUDescriptorHandleForHeapStart();
    handle.ptr += static_cast<UINT64>(slot) * resourceStride_;
    return handle;
}

D3D12_GPU_VIRTUAL_ADDRESS DxContext::ConstantsAddress(UINT frameIndex) const {
    return constants_->GetGPUVirtualAddress() + frameIndex * sizeof(FrameConstants);
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::SceneRtv() const {
    auto handle = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += SIZE_T{BufferCount} * rtvStride_;
    return handle;
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::VelocityRtv() const {
    auto handle = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += SIZE_T{BufferCount + 2} * rtvStride_;
    return handle;
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::ReactiveRtv() const {
    auto handle = SceneRtv();
    handle.ptr += SIZE_T{3} * rtvStride_;
    return handle;
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::WitchMaskRtv() const {
    auto handle = SceneRtv();
    handle.ptr += SIZE_T{4} * rtvStride_;
    return handle;
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::CityRoughnessRtv() const {
    auto handle = SceneRtv();
    handle.ptr += SIZE_T{6} * rtvStride_;
    return handle;
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::SceneDsv() const {
    return dsvHeap_->GetCPUDescriptorHandleForHeapStart();
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::NormalRtv() const {
    auto handle = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
    handle.ptr += SIZE_T{BufferCount + 1} * rtvStride_;
    return handle;
}

D3D12_CPU_DESCRIPTOR_HANDLE DxContext::SceneReadOnlyDsv() const {
    auto handle = SceneDsv();
    handle.ptr += dsvStride_;
    return handle;
}

ComPtr<ID3D12Resource> DxContext::CreateDefaultBuffer(UINT64 bytes, D3D12_RESOURCE_STATES state,
                                                      D3D12_RESOURCE_FLAGS flags) const {
    const auto desc = Buffer(bytes, flags);
    const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
    // Ordinary buffers promote from COMMON on first use. Acceleration structures require their own fixed state.
    const auto initialState = state == D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE
        ? state : D3D12_RESOURCE_STATE_COMMON;
    ComPtr<ID3D12Resource> buffer;
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, initialState,
                                              nullptr, IID_PPV_ARGS(&buffer)), "Create GPU buffer");
    return buffer;
}

ComPtr<ID3D12Resource> DxContext::CreateComputeTexture(UINT width, UINT height, RenderSlot readSlot,
        RenderSlot writeSlot, const wchar_t* name, DXGI_FORMAT format, ID3D12DescriptorHeap* views, D3D12_RESOURCE_STATES initial) const {
    if (!views) views = resourceHeap_.Get();
    const auto desc = Texture(width, height, format, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
    ComPtr<ID3D12Resource> texture;
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, initial, nullptr,
                                              IID_PPV_ARGS(&texture)), "Create compute texture");
    texture->SetName(name);
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = desc.Format;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(texture.Get(), &srv, HeapSlot(views, readSlot));
    D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
    uav.Format = desc.Format;
    uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    device_->CreateUnorderedAccessView(texture.Get(), nullptr, &uav, HeapSlot(views, writeSlot));
    return texture;
}

ComPtr<ID3D12Resource> DxContext::CreateComputeTexture2DArray(UINT w, UINT h, UINT slices, RenderSlot srv,
        RenderSlot uav, const wchar_t* name, DXGI_FORMAT format,D3D12_RESOURCE_STATES initial) const {
    auto desc = Texture(w, h, format, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    desc.DepthOrArraySize = static_cast<UINT16>(slices);
    const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
    ComPtr<ID3D12Resource> array;
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, initial, nullptr,
                                              IID_PPV_ARGS(&array)), "Create compute texture array");
    array->SetName(name);
    device_->CreateShaderResourceView(array.Get(), nullptr, CpuSlot(srv));
    device_->CreateUnorderedAccessView(array.Get(), nullptr, nullptr, CpuSlot(uav));
    return array;
}

ComPtr<ID3D12Resource> DxContext::CreateComputeTexture3D(UINT w, UINT h, UINT d, RenderSlot srv,
        RenderSlot uav, const wchar_t* name, DXGI_FORMAT format) const {
    auto desc = Texture(w, h, format, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE3D;
    desc.DepthOrArraySize = static_cast<UINT16>(d);
    auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
    ComPtr<ID3D12Resource> volume;
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, ShaderRead, nullptr,
                                              IID_PPV_ARGS(&volume)), "Create compute volume");
    volume->SetName(name);
    // Default typed views cover every depth slice of the single mip.
    device_->CreateShaderResourceView(volume.Get(), nullptr, CpuSlot(srv));
    device_->CreateUnorderedAccessView(volume.Get(), nullptr, nullptr, CpuSlot(uav));
    return volume;
}

ComPtr<ID3D12PipelineState> DxContext::CreateComputePipeline(const wchar_t* file, const wchar_t* entry,
                                                            std::ostream& log) const {
    std::string diagnostics;
    const std::wstring_view source(file), kernel(entry);
    const bool rayQuery = (source == L"Compute/FroxelFogCS.hlsl" && kernel == L"InjectCS") ||
                          (source == L"Compute/GodRaysCS.hlsl" && kernel == L"MarchCS") ||
                          (source == L"Compute/WaterReflectionCS.hlsl" && kernel == L"CSMain") ||
                          (source == L"Compute/CyberReflCS.hlsl" && kernel == L"TraceCS") ||
                          (source == L"Compute/CyberRestirCS.hlsl" && kernel == L"InitialAndTemporalCS") ||
                          ((source == L"Compute/RayLightingCS.hlsl" || source == L"Compute/DdgiCS.hlsl") && kernel == L"TraceCS");
    const auto profile = rayQuery && ommTraversalEnabled_ ? L"cs_6_9" : L"cs_6_6";
    const auto shader = shaders_.Compile(file, entry, profile, diagnostics);
    if (!diagnostics.empty()) log << diagnostics << '\n';
    if (!shader) throw std::runtime_error("Compute shader compilation failed for " + Utf8(file));
    D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = computeRoot_.Get();
    desc.CS = {shader.object->GetBufferPointer(), shader.object->GetBufferSize()};
    const auto key = std::format(L"{}_{}_{:016x}_{:016x}", file, entry, computeRootHash_, shader.contentHash);
    return psoCache_.CreateComputePipelineState(key, desc);
}

ComPtr<ID3D12PipelineState> DxContext::CreateGraphicsPipeline(
    std::wstring_view key, D3D12_GRAPHICS_PIPELINE_STATE_DESC desc,
    const ShaderCompiler::Bytecode& vs, const ShaderCompiler::Bytecode& ps) const {
    desc.VS = {vs.object->GetBufferPointer(), vs.object->GetBufferSize()};
    desc.PS = {ps.object->GetBufferPointer(), ps.object->GetBufferSize()};
    const auto name = std::format(L"{}_{:016x}_{:016x}_{:016x}", key, graphicsRootHash_, vs.contentHash, ps.contentHash);
    return psoCache_.CreateGraphicsPipelineState(name, desc);
}

ComPtr<ID3D12Resource> DxContext::CreateUploadBuffer(UINT64 bytes) const {
    const auto upload = Buffer(bytes);
    const auto heap = Heap(D3D12_HEAP_TYPE_UPLOAD);
    ComPtr<ID3D12Resource> resource;
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &upload,
                                              D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                              IID_PPV_ARGS(&resource)), "Create upload buffer");
    return resource;
}

ComPtr<ID3D12Resource> DxContext::UploadToDefaultBuffer(std::span<const std::byte> data,
        D3D12_RESOURCE_STATES state, D3D12_RESOURCE_FLAGS flags) const {
    const auto staging = CreateUploadBuffer(data.size_bytes());
    constexpr D3D12_RANGE noReads{0, 0};
    void* mapped = nullptr;
    CheckHr(staging->Map(0, &noReads, &mapped), "Map static buffer staging");
    std::memcpy(mapped, data.data(), data.size_bytes());
    staging->Unmap(0, nullptr);
    auto buffer = CreateDefaultBuffer(data.size_bytes(), D3D12_RESOURCE_STATE_COMMON, flags);
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    CheckHr(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)),
            "Create static upload allocator");
    CheckHr(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
            IID_PPV_ARGS(&list)), "Create static upload list");
    list->CopyBufferRegion(buffer.Get(), 0, staging.Get(), 0, data.size_bytes());
    if (state != D3D12_RESOURCE_STATE_COPY_DEST) {
        Transition(list.Get(), buffer.Get(), D3D12_RESOURCE_STATE_COPY_DEST, state);
    }
    SubmitImmediate(list.Get());
    return buffer;
}

ComPtr<ID3D12Resource> DxContext::CreateTexture2D(UINT width, UINT height, DXGI_FORMAT format,
        RenderSlot srvSlot, D3D12_RESOURCE_STATES initialState, const wchar_t* name) const {
    if (!width || !height) {
        throw std::invalid_argument("CreateTexture2D requires positive dimensions");
    }
    const auto desc = Texture(width, height, format, D3D12_RESOURCE_FLAG_NONE);
    const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
    ComPtr<ID3D12Resource> texture;
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            initialState, nullptr, IID_PPV_ARGS(&texture)), "Create GPU 2D texture");
    texture->SetName(name);
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = format;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(texture.Get(), &srv, CpuSlot(srvSlot));
    return texture;
}

ComPtr<ID3D12Resource> DxContext::UploadTexture2D(UINT width, UINT height, DXGI_FORMAT format,
        UINT bytesPerPixel, std::span<const std::byte> data, RenderSlot srvSlot, const wchar_t* name) const {
    return UploadTextureVolume(width, height, 1, false, format, bytesPerPixel, data, srvSlot, name);
}

ComPtr<ID3D12Resource> DxContext::UploadTexture3D(UINT size, DXGI_FORMAT format, UINT bytesPerPixel,
        std::span<const std::byte> data, RenderSlot srvSlot, const wchar_t* name) const {
    if (size > D3D12_REQ_TEXTURE3D_U_V_OR_W_DIMENSION) throw std::invalid_argument("Volume exceeds D3D12 limit");
    return UploadTextureVolume(size, size, size, true, format, bytesPerPixel, data, srvSlot, name);
}

ComPtr<ID3D12Resource> DxContext::UploadTextureVolume(UINT width, UINT height, UINT depth, bool volume,
        DXGI_FORMAT format, UINT bytesPerPixel, std::span<const std::byte> data, RenderSlot srvSlot,
        const wchar_t* name, D3D12_RESOURCE_FLAGS flags) const {
    if (!width || !height || !bytesPerPixel) {
        throw std::invalid_argument("Texture upload requires positive dimensions and pixel size");
    }
    const size_t rowBytes = size_t{width} * bytesPerPixel;
    if (data.size_bytes() < rowBytes * height * depth) {
        throw std::invalid_argument("Texture upload source buffer smaller than texture dimensions");
    }
    auto desc = Texture(width, height, format, flags);
    if (volume) {
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE3D;
        desc.DepthOrArraySize = static_cast<UINT16>(depth);
    }
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT numRows = 0;
    UINT64 rowSizeInBytes = 0;
    UINT64 totalBytes = 0;
    device_->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, &numRows, &rowSizeInBytes, &totalBytes);
    if (numRows != height || rowSizeInBytes != rowBytes) {
        throw std::runtime_error("Texture upload footprint mismatch");
    }
    const auto staging = CreateUploadBuffer(totalBytes);
    constexpr D3D12_RANGE noReads{0, 0};
    void* mapped = nullptr;
    CheckHr(staging->Map(0, &noReads, &mapped), "Map texture upload staging");
    auto* dst = static_cast<std::byte*>(mapped) + footprint.Offset;
    const size_t dstPitch = footprint.Footprint.RowPitch;
    for (UINT row = 0; row < height * depth; ++row) {
        std::memcpy(dst + size_t{row} * dstPitch, data.data() + size_t{row} * rowBytes, rowBytes);
    }
    staging->Unmap(0, nullptr);

    const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
    ComPtr<ID3D12Resource> texture;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&texture)), "Create GPU texture");
    texture->SetName(name);
    CheckHr(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)),
            "Create texture upload allocator");
    CheckHr(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
            IID_PPV_ARGS(&list)), "Create texture upload list");

    D3D12_TEXTURE_COPY_LOCATION dstLoc{};
    dstLoc.pResource = texture.Get();
    dstLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dstLoc.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION srcLoc{};
    srcLoc.pResource = staging.Get();
    srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    srcLoc.PlacedFootprint = footprint;
    list->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, nullptr);
    Transition(list.Get(), texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, ShaderRead);
    SubmitImmediate(list.Get());

    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = format;
    srv.ViewDimension = volume ? D3D12_SRV_DIMENSION_TEXTURE3D : D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    if (volume) srv.Texture3D.MipLevels = 1;
    else srv.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(texture.Get(), &srv, CpuSlot(srvSlot));
    return texture;
}

ComPtr<ID3D12Resource> DxContext::UploadTexture2DDds(DdsImage image, RenderSlot slot, const wchar_t* name) const {
    return UploadTexture2DArrayDds(std::span(&image, 1), slot, name);
}

ComPtr<ID3D12Resource> DxContext::UploadTexture2DArrayDds(std::span<DdsImage> images, RenderSlot slot, const wchar_t* name) const {
    if (images.empty()) throw std::invalid_argument("Empty DDS array");
    const auto& first = images.front();
    std::vector<std::vector<std::vector<uint8_t>>> layers;
    for (auto& image : images) {
        if (image.format != first.format || image.width != first.width || image.height != first.height)
            throw std::runtime_error("Mismatched DDS layers");
        layers.push_back(std::move(image.mips));
    }
    return UploadTexture2DArray(first.width, first.height, static_cast<UINT>(layers.size()), first.format, layers, slot, name);
}

ComPtr<ID3D12Resource> DxContext::UploadTexture2DMips(
        UINT width, UINT height, DXGI_FORMAT format,
        const std::vector<std::vector<uint8_t>>& mips, RenderSlot srvSlot, const wchar_t* name) const {
    std::vector<std::vector<std::vector<uint8_t>>> layers(1, mips);
    return UploadTexture2DArray(width, height, 1, format, layers, srvSlot, name);
}

ComPtr<ID3D12Resource> DxContext::UploadTexture2DArray(
        UINT width, UINT height, UINT layers, DXGI_FORMAT format,
        const std::vector<std::vector<std::vector<uint8_t>>>& layerMips,
        RenderSlot srvSlot, const wchar_t* name) const {
    if (!width || !height || !layers || layerMips.size() != layers || layerMips[0].empty()) {
        throw std::invalid_argument("UploadTexture2DArray invalid dimensions or mip array");
    }
    const UINT mipCount = static_cast<UINT>(layerMips[0].size());
    for (UINT l = 0; l < layers; ++l) {
        if (layerMips[l].size() != mipCount) {
            throw std::invalid_argument("UploadTexture2DArray mismatched mip count across layers");
        }
    }

    D3D12_RESOURCE_DESC desc = Texture(width, height, format, D3D12_RESOURCE_FLAG_NONE);
    desc.DepthOrArraySize = static_cast<UINT16>(layers);
    desc.MipLevels = static_cast<UINT16>(mipCount);

    const UINT numSubresources = layers * mipCount;
    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints(numSubresources);
    std::vector<UINT> numRows(numSubresources);
    std::vector<UINT64> rowSizes(numSubresources);
    UINT64 totalBytes = 0;
    device_->GetCopyableFootprints(&desc, 0, numSubresources, 0, footprints.data(),
                                    numRows.data(), rowSizes.data(), &totalBytes);

    const auto staging = CreateUploadBuffer(totalBytes);
    constexpr D3D12_RANGE noReads{0, 0};
    void* mapped = nullptr;
    CheckHr(staging->Map(0, &noReads, &mapped), "Map texture array upload staging");
    auto* baseDst = static_cast<std::byte*>(mapped);

    for (UINT layer = 0; layer < layers; ++layer) {
        for (UINT mip = 0; mip < mipCount; ++mip) {
            const UINT sub = mip + layer * mipCount;
            const auto& src = layerMips[layer][mip];
            const size_t srcRowBytes = static_cast<size_t>(rowSizes[sub]);
            if (src.size() != srcRowBytes * numRows[sub]) {
                staging->Unmap(0, nullptr);
                throw std::runtime_error("UploadTexture2DArray subresource footprint mismatch");
            }
            auto* dst = baseDst + footprints[sub].Offset;
            const size_t dstPitch = footprints[sub].Footprint.RowPitch;
            for (UINT row = 0; row < numRows[sub]; ++row) {
                std::memcpy(dst + size_t{row} * dstPitch, src.data() + size_t{row} * srcRowBytes, srcRowBytes);
            }
        }
    }
    staging->Unmap(0, nullptr);

    const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
    ComPtr<ID3D12Resource> texture;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&texture)), "Create GPU 2D texture array");
    texture->SetName(name);
    CheckHr(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)),
            "Create texture array upload allocator");
    CheckHr(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
            IID_PPV_ARGS(&list)), "Create texture array upload list");

    for (UINT sub = 0; sub < numSubresources; ++sub) {
        D3D12_TEXTURE_COPY_LOCATION dstLoc{};
        dstLoc.pResource = texture.Get();
        dstLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dstLoc.SubresourceIndex = sub;
        D3D12_TEXTURE_COPY_LOCATION srcLoc{};
        srcLoc.pResource = staging.Get();
        srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        srcLoc.PlacedFootprint = footprints[sub];
        list->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, nullptr);
    }
    Transition(list.Get(), texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, ShaderRead);
    SubmitImmediate(list.Get());

    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = format;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    if (layers == 1) {
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels = mipCount;
    } else {
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
        srv.Texture2DArray.MipLevels = mipCount;
        srv.Texture2DArray.ArraySize = layers;
    }
    device_->CreateShaderResourceView(texture.Get(), &srv, CpuSlot(srvSlot));
    return texture;
}

void DxContext::SubmitImmediate(ID3D12GraphicsCommandList* list) const {
    ComPtr<ID3D12Fence> fence;
    Microsoft::WRL::Wrappers::Event event;
    event.Attach(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!event.IsValid()) CheckHr(HRESULT_FROM_WIN32(GetLastError()), "Create immediate submit event");
    CheckHr(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "Create immediate submit fence");
    CheckHr(list->Close(), "Close immediate command list");
    ID3D12CommandList* submitted[] = {list};
    queue_->ExecuteCommandLists(1, submitted);
    CheckHr(queue_->Signal(fence.Get(), 1), "Signal immediate submit fence");
    CheckHr(fence->SetEventOnCompletion(1, event.Get()), "Wait for immediate commands");
    if (WaitForSingleObject(event.Get(), INFINITE) != WAIT_OBJECT_0) {
        CheckHr(HRESULT_FROM_WIN32(GetLastError()), "Wait for immediate submit event");
    }
    CheckHr(device_->GetDeviceRemovedReason(), "Immediate command GPU status");
}

void DxContext::CreateTargets() {
    auto rtv = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
    for (UINT i = 0; i < BufferCount; ++i) {
        CheckHr(swapchain_->GetBuffer(i, IID_PPV_ARGS(&frames_[i].backbuffer)), "Get swap chain buffer");
        device_->CreateRenderTargetView(frames_[i].backbuffer.Get(), nullptr, rtv);
        rtv.ptr += rtvStride_;
    }

    if (capabilities_.dlssFgActive) {
        auto desc = Texture(displayWidth_, displayHeight_, backbufferFormat_, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
        hudlessColor_.Reset();
        CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&hudlessColor_)), "Create HUD-less target");
        auto hudRtv = SceneRtv();
        hudRtv.ptr += SIZE_T{5} * rtvStride_;
        device_->CreateRenderTargetView(hudlessColor_.Get(), nullptr, hudRtv);
        device_->CreateShaderResourceView(hudlessColor_.Get(), nullptr, CpuSlot(SRV_HudlessColor));
    }
    CreateRenderTargets();
    taaHistory_[0] = CreateComputeTexture(displayWidth_, displayHeight_, SRV_TaaHistoryA, UAV_TaaHistoryA, L"TAA history A", sceneColorFormat_);
    taaHistory_[1] = CreateComputeTexture(displayWidth_, displayHeight_, SRV_TaaHistoryB, UAV_TaaHistoryB, L"TAA history B", sceneColorFormat_);
    upscaledColor_ = CreateComputeTexture(displayWidth_, displayHeight_, SRV_UpscaledColor, UAV_UpscaledColor, L"Upscaler output", DXGI_FORMAT_R16G16B16A16_FLOAT);
    const UINT tilesX = (displayWidth_ + 15) / 16, tilesY = (displayHeight_ + 15) / 16;
    motionBlurTileMax_ = CreateComputeTexture(tilesX, tilesY, SRV_MotionBlurTileMax, UAV_MotionBlurTileMax, L"Blur tile max", VelocityFormat);
    motionBlurNeighborMax_ = CreateComputeTexture(tilesX, tilesY, SRV_MotionBlurNeighborMax, UAV_MotionBlurNeighborMax, L"Blur neighbor max", VelocityFormat);
    motionBlurOut_ = CreateComputeTexture(displayWidth_, displayHeight_, SRV_MotionBlurOut, UAV_MotionBlurOut, L"Motion blur output", DXGI_FORMAT_R16G16B16A16_FLOAT);
    const UINT halfW = (displayWidth_ + 1) / 2, halfH = (displayHeight_ + 1) / 2;
    const UINT quarterW = (displayWidth_ + 3) / 4, quarterH = (displayHeight_ + 3) / 4;
    for (UINT i = 0; i < bloomDown_.size(); ++i) {
        const UINT divisor = 2u << i;
        const UINT w = (displayWidth_ + divisor - 1) / divisor, h = (displayHeight_ + divisor - 1) / divisor;
        bloomDown_[i] = CreateComputeTexture(w, h, static_cast<RenderSlot>(SRV_BloomDown0 + i),
            static_cast<RenderSlot>(UAV_BloomDown0 + i), L"Bloom downsample", sceneColorFormat_);
        if (i < bloomUp_.size()) {
            bloomUp_[i] = CreateComputeTexture(w, h, static_cast<RenderSlot>(SRV_BloomUp0 + i),
                static_cast<RenderSlot>(UAV_BloomUp0 + i), L"Bloom upsample", sceneColorFormat_);
        }
    }
    luminanceHistogram_ = CreateDefaultBuffer(64 * sizeof(UINT), D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                               D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    D3D12_UNORDERED_ACCESS_VIEW_DESC bins{};
    bins.Format = DXGI_FORMAT_R32_TYPELESS;
    bins.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
    bins.Buffer.NumElements = 64;
    bins.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
    device_->CreateUnorderedAccessView(luminanceHistogram_.Get(), nullptr, &bins, CpuSlot(UAV_LuminanceHistogram));
    constexpr float initialExposure[]{1.0f, 0.22f};
    exposureTex_ = UploadTextureVolume(1, 1, 1, false, DXGI_FORMAT_R32G32_FLOAT, sizeof(initialExposure),
        std::as_bytes(std::span{initialExposure}), SRV_Exposure, L"Adapted exposure", D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    device_->CreateUnorderedAccessView(exposureTex_.Get(), nullptr, nullptr, CpuSlot(UAV_Exposure));
    lensFlare_ = CreateComputeTexture(quarterW, quarterH, SRV_LensFlare, UAV_LensFlare, L"Lens flare", sceneColorFormat_);
    dofCoc_ = CreateComputeTexture(halfW, halfH, SRV_DofCoc, UAV_DofCoc, L"Signed CoC", DXGI_FORMAT_R16_FLOAT);
    dofColorA_ = CreateComputeTexture(halfW, halfH, SRV_DofColorA, UAV_DofColorA, L"Bokeh gather", DXGI_FORMAT_R16G16B16A16_FLOAT);
    dofColorB_ = CreateComputeTexture(halfW, halfH, SRV_DofColorB, UAV_DofColorB, L"Bokeh tent", DXGI_FORMAT_R16G16B16A16_FLOAT);
}

void DxContext::BuildHiZ(UINT frameIndex, UINT width, UINT height, UINT mips) {
    commands_->SetComputeRootSignature(computeRoot_.Get());
    commands_->SetComputeRootConstantBufferView(FrameCB,ConstantsAddress(frameIndex));
    commands_->SetComputeRootDescriptorTable(Samplers,SamplerTable());
    Transition(commands_.Get(),hizTex_.Get(),ShaderRead,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    D3D12_RESOURCE_BARRIER order{};
    order.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    order.UAV.pResource = hizTex_.Get();
    for (UINT mip=0; mip<mips; ++mip) {
        const UINT w = std::max(1u,width>>mip), h = std::max(1u,height>>mip);
        const UINT constants[]{mip,w,h};
        commands_->SetComputeRoot32BitConstants(PassConstants,3,constants,0);
        commands_->SetPipelineState(mip ? hizReduce_.Get() : hizFirst_.Get());
        commands_->Dispatch((w+7)/8,(h+7)/8,1);
        if (mip+1 < mips) commands_->ResourceBarrier(1,&order);
    }
    Transition(commands_.Get(),hizTex_.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,ShaderRead);
}

void DxContext::CreateRenderTargets() {
    const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
    const auto color = Texture(renderAllocWidth_, renderAllocHeight_, sceneColorFormat_, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &color, ShaderRead, nullptr,
                                              IID_PPV_ARGS(&sceneColor_)), "Create HDR scene target");
    sceneColor_->SetName(L"Scene color HDR");
    device_->CreateRenderTargetView(sceneColor_.Get(), nullptr, SceneRtv());

    const auto depth = Texture(renderAllocWidth_, renderAllocHeight_, DXGI_FORMAT_R32_TYPELESS, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
    D3D12_CLEAR_VALUE depthClear{};
    depthClear.Format = SceneDepthFormat;
    depthClear.DepthStencil.Depth = 0.0f;
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &depth, ShaderRead, &depthClear,
                                              IID_PPV_ARGS(&sceneDepth_)), "Create shader-readable scene depth");
    sceneDepth_->SetName(L"Scene depth");
    D3D12_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = SceneDepthFormat;
    dsv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    dsv.Flags = D3D12_DSV_FLAG_NONE;
    device_->CreateDepthStencilView(sceneDepth_.Get(), &dsv, SceneDsv());
    dsv.Flags = D3D12_DSV_FLAG_READ_ONLY_DEPTH;
    device_->CreateDepthStencilView(sceneDepth_.Get(), &dsv, SceneReadOnlyDsv());
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = sceneColorFormat_;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(sceneColor_.Get(), &srv, CpuSlot(SRV_SceneColor));
    srv.Format = DXGI_FORMAT_R32_FLOAT;
    device_->CreateShaderResourceView(sceneDepth_.Get(), &srv, CpuSlot(SRV_SceneDepth));
    auto hizDesc = Texture(std::bit_floor(std::min(renderAllocWidth_,2048u)),
                           std::bit_floor(std::min(renderAllocHeight_,1024u)),DXGI_FORMAT_R32_FLOAT,
                           D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    hizDesc.MipLevels = static_cast<UINT16>(std::min(10,std::bit_width(std::max(UINT(hizDesc.Width),hizDesc.Height))));
    CheckHr(device_->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&hizDesc,ShaderRead,nullptr,
                                              IID_PPV_ARGS(hizTex_.ReleaseAndGetAddressOf())), "Create reverse-Z pyramid");
    hizTex_->SetName(L"Reverse-Z minimum pyramid");
    auto hizSrv = srv;
    hizSrv.Texture2D.MipLevels = hizDesc.MipLevels;
    device_->CreateShaderResourceView(hizTex_.Get(),&hizSrv,CpuSlot(SRV_HiZ));
    for (UINT mip=0; mip<hizDesc.MipLevels; ++mip) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
        uav.Format = hizDesc.Format;
        uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
        uav.Texture2D.MipSlice = mip;
        device_->CreateUnorderedAccessView(hizTex_.Get(),nullptr,&uav,CpuSlot(static_cast<RenderSlot>(UAV_HiZMip0+mip)));
    }
    hizValid_ = false;
    const auto makeCopy = [&](auto& target, DXGI_FORMAT format, DXGI_FORMAT viewFormat, RenderSlot slot, const wchar_t* name) {
        const auto desc = Texture(renderAllocWidth_, renderAllocHeight_, format, D3D12_RESOURCE_FLAG_NONE);
        CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, ShaderRead, nullptr,
                                                  IID_PPV_ARGS(&target)), "Create pre-water scene copy");
        target->SetName(name);
        auto view = srv;
        view.Format = viewFormat;
        device_->CreateShaderResourceView(target.Get(), &view, CpuSlot(slot));
    };
    makeCopy(preWaterColor_, color.Format, color.Format, SRV_PreWaterColor, L"Pre-water color");
    makeCopy(preWaterDepth_, depth.Format, DXGI_FORMAT_R32_FLOAT, SRV_PreWaterDepth, L"Pre-water depth");
    const auto prepassTarget = [&](Ptr<ID3D12Resource>& resource, DXGI_FORMAT format, const float (&value)[4],
                                   D3D12_CPU_DESCRIPTOR_HANDLE target, RenderSlot slot, const wchar_t* name, RenderSlot uav = RenderSlotCapacity) {
        const auto desc = Texture(renderAllocWidth_, renderAllocHeight_, format, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET |
            (uav != RenderSlotCapacity ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE));
        D3D12_CLEAR_VALUE clear{};
        clear.Format = format;
        std::copy_n(value, 4, clear.Color);
        CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, ShaderRead, &clear,
                                                 IID_PPV_ARGS(&resource)), "Create prepass target");
        resource->SetName(name);
        device_->CreateRenderTargetView(resource.Get(), nullptr, target);
        if (uav != RenderSlotCapacity)
            device_->CreateUnorderedAccessView(resource.Get(), nullptr, nullptr, CpuSlot(uav));
        srv.Format = format;
        device_->CreateShaderResourceView(resource.Get(), &srv, CpuSlot(slot));
    };
    prepassTarget(sceneNormal_, NormalFormat, NormalClear, NormalRtv(), SRV_SceneNormal, L"Geometric normal and class");
    prepassTarget(velocity_, VelocityFormat, VelocityClear, VelocityRtv(), SRV_Velocity, L"Full scene velocity", UAV_Velocity);
    prepassTarget(reactiveMask_, DXGI_FORMAT_R8_UNORM, NormalClear, ReactiveRtv(), SRV_ReactiveMask, L"Reactive mask", UAV_ReactiveMask);
    prepassTarget(witchMask_, DXGI_FORMAT_R8_UNORM, NormalClear, WitchMaskRtv(), SRV_WitchMask, L"Witch mask");
    prepassTarget(cityRoughness_, DXGI_FORMAT_R8G8_UNORM, CityRoughClear, CityRoughnessRtv(), SRV_CityRoughness, L"City thin G-Buffer roughness");
    if (vrsTier2Supported_) {
        vrsImage_ = CreateComputeTexture((renderAllocWidth_ + vrsTileSize_ - 1) / vrsTileSize_,
            (renderAllocHeight_ + vrsTileSize_ - 1) / vrsTileSize_, SRV_VrsImage, UAV_VrsImage, L"Shading rates",
            DXGI_FORMAT_R8_UINT, nullptr, D3D12_RESOURCE_STATE_SHADING_RATE_SOURCE);
    }

    hasHistory_ = false;
    godRaysActiveLastFrame_ = false;

    const UINT halfW = std::max(1u, (renderAllocWidth_ + 1) / 2), halfH = std::max(1u, (renderAllocHeight_ + 1) / 2);
    cloudDepth_[0] = CreateComputeTexture(halfW, halfH, SRV_CloudDepthA, UAV_CloudDepthA, L"Cloud tile depths A", DXGI_FORMAT_R32G32_FLOAT);
    cloudDepth_[1] = CreateComputeTexture(halfW, halfH, SRV_CloudDepthB, UAV_CloudDepthB, L"Cloud tile depths B", DXGI_FORMAT_R32G32_FLOAT);
    cloudHistory_[0] = CreateComputeTexture(halfW, halfH, SRV_CloudHistA, UAV_CloudHistA, L"Cloud history A");
    cloudHistory_[1] = CreateComputeTexture(halfW, halfH, SRV_CloudHistB, UAV_CloudHistB, L"Cloud history B");
    contactShadow_ = CreateComputeTexture(renderAllocWidth_, renderAllocHeight_, SRV_ContactShadow, UAV_ContactShadow,
                                          L"Contact shadows", DXGI_FORMAT_R8_UNORM);
    if (dxrEnabled_) {
        rtLightRaw_ = CreateComputeTexture(halfW, halfH, SRV_RtLightRaw, UAV_RtLightRaw, L"Ray lighting raw");
        rtLightHistory_[0] = CreateComputeTexture(halfW, halfH, SRV_RtLightHistA, UAV_RtLightHistA, L"Ray lighting history A");
        rtLightHistory_[1] = CreateComputeTexture(halfW, halfH, SRV_RtLightHistB, UAV_RtLightHistB, L"Ray lighting history B");
        rtMoments_[0] = CreateComputeTexture(halfW, halfH, SRV_RtMomentsA, UAV_RtMomentsA, L"SVGF moments A");
        rtMoments_[1] = CreateComputeTexture(halfW, halfH, SRV_RtMomentsB, UAV_RtMomentsB, L"SVGF moments B");
        rtAtrousPing_ = CreateComputeTexture(halfW, halfH, SRV_RtAtrousPing, UAV_RtAtrousPing, L"SVGF wavelet intermediate");
        waterReflRaw_ = CreateComputeTexture(halfW, halfH, SRV_WaterReflRaw, UAV_WaterReflRaw, L"Water reflection raw");
        waterReflMeta_ = CreateComputeTexture(halfW, halfH, SRV_WaterReflMeta, UAV_WaterReflMeta, L"Water surface metadata");
        waterReflHistory_[0] = CreateComputeTexture(halfW, halfH, SRV_WaterReflHistA, UAV_WaterReflHistA, L"Water reflection history A");
        waterReflHistory_[1] = CreateComputeTexture(halfW, halfH, SRV_WaterReflHistB, UAV_WaterReflHistB, L"Water reflection history B");
        waterReflFiltered_ = CreateComputeTexture(halfW, halfH, SRV_WaterReflFiltered, UAV_WaterReflFiltered, L"Water reflection filtered");
        waterReflPrevMeta_ = CreateComputeTexture(halfW, halfH, SRV_WaterReflPrevMeta, UAV_WaterReflPrevMeta, L"Previous water surface metadata");
        rtLightFiltered_ = CreateComputeTexture(halfW, halfH, SRV_RtLight, UAV_RtLight, L"Ray lighting filtered");

        cityReflRaw_ = CreateComputeTexture(halfW, halfH, SRV_CityReflRaw, UAV_CityReflRaw, L"Cyber city reflection raw");
        cityReflMeta_ = CreateComputeTexture(halfW, halfH, SRV_CityReflMeta, UAV_CityReflMeta, L"Cyber city reflection meta");
        cityReflHistory_[0] = CreateComputeTexture(halfW, halfH, SRV_CityReflHistA, UAV_CityReflHistA, L"Cyber city reflection history A");
        cityReflHistory_[1] = CreateComputeTexture(halfW, halfH, SRV_CityReflHistB, UAV_CityReflHistB, L"Cyber city reflection history B");
        cityReflFiltered_ = CreateComputeTexture(halfW, halfH, SRV_CityReflFiltered, UAV_CityReflFiltered, L"Cyber city reflection filtered");
        cityReflPrevMeta_ = CreateComputeTexture(halfW, halfH, SRV_CityReflPrevMeta, UAV_CityReflPrevMeta, L"Previous cyber city reflection meta");

        restirRaw_ = CreateComputeTexture(halfW, halfH, SRV_RestirRaw, UAV_RestirRaw, L"Cyber ReSTIR DI raw");
        restirHistory_[0] = CreateComputeTexture(halfW, halfH, SRV_RestirHistA, UAV_RestirHistA, L"Cyber ReSTIR DI history A");
        restirHistory_[1] = CreateComputeTexture(halfW, halfH, SRV_RestirHistB, UAV_RestirHistB, L"Cyber ReSTIR DI history B");
        restirFiltered_ = CreateComputeTexture(halfW, halfH, SRV_RestirFiltered, UAV_RestirFiltered, L"Cyber ReSTIR DI filtered");
        const UINT64 resBytes = UINT64{halfW} * halfH * 16ull;
        for (int r = 0; r < 2; ++r) {
            restirRes_[r] = CreateDefaultBuffer(resBytes, ShaderRead, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
            restirRes_[r]->SetName(r == 0 ? L"ReSTIR Reservoir A" : L"ReSTIR Reservoir B");
            D3D12_SHADER_RESOURCE_VIEW_DESC rsrv{};
            rsrv.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
            rsrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            rsrv.Buffer.NumElements = halfW * halfH;
            rsrv.Buffer.StructureByteStride = 16;
            device_->CreateShaderResourceView(restirRes_[r].Get(), &rsrv, CpuSlot(r == 0 ? SRV_RestirResA : SRV_RestirResB));
            D3D12_UNORDERED_ACCESS_VIEW_DESC ruav{};
            ruav.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
            ruav.Buffer.NumElements = halfW * halfH;
            ruav.Buffer.StructureByteStride = 16;
            device_->CreateUnorderedAccessView(restirRes_[r].Get(), nullptr, &ruav, CpuSlot(r == 0 ? UAV_RestirResA : UAV_RestirResB));
        }
    }
    const UINT quarterW = std::max(1u, (renderAllocWidth_ + 3u) / 4u), quarterH = std::max(1u, (renderAllocHeight_ + 3u) / 4u);
    godRaysHistory_[0] = CreateComputeTexture(quarterW, quarterH, SRV_GodRaysHistA, UAV_GodRaysHistA, L"God rays history A");
    godRaysHistory_[1] = CreateComputeTexture(quarterW, quarterH, SRV_GodRaysHistB, UAV_GodRaysHistB, L"God rays history B");
    godRaysRaw_ = CreateComputeTexture(quarterW, quarterH, SRV_GodRaysRaw, UAV_GodRaysRaw, L"God rays horizontal");
    godRays_ = CreateComputeTexture(quarterW, quarterH, SRV_GodRays, UAV_GodRays, L"God rays filtered");
}

void DxContext::CreateRootSignature() {
    static_assert(SRV_SceneDepth == SRV_SceneColor + 1);
    const D3D12_DESCRIPTOR_RANGE sceneViews{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 0, 0, 0};
    const D3D12_DESCRIPTOR_RANGE samplerRange{D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, 3, 0, 0, 0};
    D3D12_ROOT_PARAMETER parameters[4]{};
    parameters[FrameCB].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    parameters[SceneViews].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[SceneViews].DescriptorTable = {1, &sceneViews};
    parameters[PassConstants].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[PassConstants].Constants = {1, 0, PassConstantCount};
    parameters[Samplers].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[Samplers].DescriptorTable = {1, &samplerRange};
    // Explicit sampler heap (s0..s2) isolates our samplers from 3rd-party static-sampler tables
    // (fixes NVIDIA driver static-sampler aliasing when Streamline and FidelityFX coexist).
    const auto create = [&](ComPtr<ID3D12RootSignature>& root, D3D12_ROOT_SIGNATURE_FLAGS flags) {
        const D3D12_ROOT_SIGNATURE_DESC desc{static_cast<UINT>(std::size(parameters)), parameters,
            0, nullptr,
            flags | D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED |
                    D3D12_ROOT_SIGNATURE_FLAG_SAMPLER_HEAP_DIRECTLY_INDEXED};
        ComPtr<ID3DBlob> signature, errors;
        const HRESULT result = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1,
                                                           &signature, &errors);
        if (FAILED(result) && errors) log_ << static_cast<const char*>(errors->GetBufferPointer()) << '\n';
        CheckHr(result, "Serialize root signature");
        CheckHr(device_->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                IID_PPV_ARGS(&root)), "Create root signature");
        render_cache::Fnv1a hash;
        hash.AddBytes(signature->GetBufferPointer(), signature->GetBufferSize());
        return hash.Value();
    };
    graphicsRootHash_ = create(root_, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
    computeRootHash_ = create(computeRoot_, D3D12_ROOT_SIGNATURE_FLAG_NONE);
}

bool DxContext::ReloadShaders() {
    if (sky_) {
        WaitForGpu();
        ShaderCompiler::ClearShaderMemoryCache();
    }
    const auto start = std::chrono::steady_clock::now();
    bool success = false;
    try {
        const auto compile = [this](const wchar_t* file, const wchar_t* entry, const wchar_t* target) {
            std::string diagnostics;
            auto shader = shaders_.Compile(file, entry, target, diagnostics);
            if (!diagnostics.empty()) log_ << diagnostics << '\n';
            if (!shader) throw std::runtime_error("DXC returned no shader object");
            return shader;
        };
        const auto vs = compile(L"PostProcess.hlsl", L"FullscreenVS", L"vs_6_6");
        const auto skyVs = compile(L"PostProcess.hlsl", L"SkyVS", L"vs_6_6");
        const auto skyPs = compile(L"SkyCloudsPS.hlsl", L"SkyPS", L"ps_6_6");
        const auto postPs = compile(L"PostProcess.hlsl", L"PostClosedPS", L"ps_6_6");
        const auto postUiPs = compile(L"PostProcess.hlsl", L"PostPS", L"ps_6_6");
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = root_.Get();
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable = TRUE;
        auto& blend = desc.BlendState.RenderTarget[0];
        blend.SrcBlend = blend.SrcBlendAlpha = D3D12_BLEND_ONE;
        blend.DestBlend = blend.DestBlendAlpha = D3D12_BLEND_ZERO;
        blend.BlendOp = blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.LogicOp = D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        // Early-Z sky pass runs AFTER opaque terrain/props/grass/witch so occluded cloud pixels are skipped!
        desc.DepthStencilState.DepthEnable = TRUE;
        desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        desc.SampleMask = UINT_MAX;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = sceneColorFormat_;
        desc.DSVFormat = SceneDepthFormat;
        desc.SampleDesc.Count = 1;
        auto sky = CreateGraphicsPipeline(L"Sky", desc, skyVs, skyPs);
        desc.DepthStencilState.DepthEnable = FALSE;
        desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        desc.DSVFormat = DXGI_FORMAT_UNKNOWN;
        AtmospherePipelines atmosphere;
        blend.BlendEnable = TRUE;
        blend.DestBlend = D3D12_BLEND_SRC_ALPHA;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
        atmosphere.composite = CreateGraphicsPipeline(L"CloudComposite", desc, vs,
            compile(L"CloudCompositePS.hlsl", L"CompositePS", L"ps_6_6"));
        blend.BlendEnable = FALSE;
        blend.DestBlend = D3D12_BLEND_ZERO;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.RTVFormats[0] = backbufferFormat_;
        auto post = CreateGraphicsPipeline(hdrActive_ ? L"PostProcess_HDR10" : L"PostProcess_SDR", desc, vs, postPs);
        auto postHud = CreateGraphicsPipeline(L"FlightHUD", desc, vs,
            compile(L"PostProcess.hlsl", L"FlightHudPS", L"ps_6_6"));
        auto postUi = CreateGraphicsPipeline(hdrActive_ ? L"PostUI_HDR10" : L"PostUI_SDR", desc, vs, postUiPs);
        OpticalPipelines optical;
        optical.prefilter = CreateComputePipeline(L"Compute/BloomCS.hlsl", L"PrefilterCS", log_);
        optical.downsample = CreateComputePipeline(L"Compute/BloomCS.hlsl", L"DownsampleCS", log_);
        optical.upsample = CreateComputePipeline(L"Compute/BloomCS.hlsl", L"UpsampleCS", log_);
        optical.histogram = CreateComputePipeline(L"Compute/AutoExposureCS.hlsl", L"HistogramCS", log_);
        optical.clearHistogram = CreateComputePipeline(L"Compute/AutoExposureCS.hlsl", L"ClearHistogramCS", log_);
        optical.adapt = CreateComputePipeline(L"Compute/AutoExposureCS.hlsl", L"AdaptCS", log_);
        optical.flare = CreateComputePipeline(L"Compute/LensFlareCS.hlsl", L"LensFlareCS", log_);
        optical.coc = CreateComputePipeline(L"Compute/BokehDofCS.hlsl", L"CocCS", log_);
        optical.gather = CreateComputePipeline(L"Compute/BokehDofCS.hlsl", L"BokehGatherCS", log_);
        optical.tent = CreateComputePipeline(L"Compute/BokehDofCS.hlsl", L"BokehTentCS", log_);
        optical.tileMax = CreateComputePipeline(L"Compute/MotionBlurCS.hlsl", L"TileMaxCS", log_);
        optical.neighborMax = CreateComputePipeline(L"Compute/MotionBlurCS.hlsl", L"NeighborMaxCS", log_);
        optical.blurGather = CreateComputePipeline(L"Compute/MotionBlurCS.hlsl", L"GatherCS", log_);
        auto hizFirst = CreateComputePipeline(L"Compute/HiZBuildCS.hlsl",L"Mip0CS",log_);
        auto hizReduce = CreateComputePipeline(L"Compute/HiZBuildCS.hlsl",L"DownsampleCS",log_);
        auto fill = CreateComputePipeline(L"Compute/MotionVectorFillCS.hlsl", L"CSMain", log_);
        auto rate = CreateComputePipeline(L"Compute/VrsRateCS.hlsl", L"CSMain", log_);
        auto taa = CreateComputePipeline(L"Compute/TaaCS.hlsl", L"CSMain", log_);
        constexpr auto lutFile = L"Compute/AtmosphereLutCS.hlsl";
        constexpr auto noiseFile = L"Compute/CloudNoiseGenCS.hlsl";
        constexpr auto fogFile = L"Compute/FroxelFogCS.hlsl";
        atmosphere.transmittance = CreateComputePipeline(lutFile, L"TransmittanceCS", log_);
        atmosphere.multiScatter = CreateComputePipeline(lutFile, L"MultiScatterCS", log_);
        atmosphere.skyView = CreateComputePipeline(lutFile, L"SkyViewCS", log_);
        atmosphere.aerial = CreateComputePipeline(lutFile, L"AerialPerspectiveCS", log_);
        atmosphere.shape = CreateComputePipeline(noiseFile, L"ShapeNoiseCS", log_);
        atmosphere.detail = CreateComputePipeline(noiseFile, L"DetailNoiseCS", log_);
        atmosphere.shadow = CreateComputePipeline(L"Compute/CloudShadowCS.hlsl", L"CloudShadowCS", log_);
        atmosphere.integrate = CreateComputePipeline(fogFile, L"IntegrateCS", log_);
        if (!dxrEnabled_) atmosphere.inject = CreateComputePipeline(fogFile, L"InjectRasterCS", log_);
        auto clouds = CreateComputePipeline(L"Compute/CloudsCS.hlsl", L"CSMain", log_);
        auto contact = CreateComputePipeline(L"Compute/SvgfCS.hlsl", L"ContactShadowCS", log_);
        auto lightCluster = CreateComputePipeline(L"Compute/LightClusterCS.hlsl", L"CSMain", log_);
        ComPtr<ID3D12PipelineState> ddgiTrace, ddgiIrrBlend, ddgiDistBlend, ddgiBorder;
        ComPtr<ID3D12PipelineState> waterTemporal, waterFilter;
        ComPtr<ID3D12PipelineState> march, filterH, filterV, rtTrace, rtTemporal, rtFilter, waterRefl;
        ComPtr<ID3D12PipelineState> cityReflTrace, cityReflTemporal, cityReflFilter, restirInitial, restirSpatial;
        if (dxrEnabled_) {
            const auto rayPipelines = [&] {
                atmosphere.inject = CreateComputePipeline(fogFile, L"InjectCS", log_);
                ddgiTrace = CreateComputePipeline(L"Compute/DdgiCS.hlsl", L"TraceCS", log_);
                rtTrace = CreateComputePipeline(L"Compute/RayLightingCS.hlsl", L"TraceCS", log_);
                waterRefl = CreateComputePipeline(L"Compute/WaterReflectionCS.hlsl", L"CSMain", log_);
                cityReflTrace = CreateComputePipeline(L"Compute/CyberReflCS.hlsl", L"TraceCS", log_);
                restirInitial = CreateComputePipeline(L"Compute/CyberRestirCS.hlsl", L"InitialAndTemporalCS", log_);
                march = CreateComputePipeline(L"Compute/GodRaysCS.hlsl", L"MarchCS", log_);
            };
            try {
                rayPipelines();
            } catch (const std::exception& error) {
                // A live BLAS may already reference OMMs. Keep its existing PSOs on a failed reload.
                if (sky_ || !OmmTraversalEnabled()) throw;
                log_ << "OMM shader opt-in unavailable: " << error.what() << "; using non-opaque triangles\n";
                ommTraversalEnabled_ = false;
                rayPipelines();
            }
            ddgiIrrBlend = CreateComputePipeline(L"Compute/DdgiCS.hlsl", L"BlendIrradianceCS", log_);
            ddgiDistBlend = CreateComputePipeline(L"Compute/DdgiCS.hlsl", L"BlendDistanceCS", log_);
            ddgiBorder = CreateComputePipeline(L"Compute/DdgiCS.hlsl", L"CopyBorderCS", log_);
            rtTemporal = CreateComputePipeline(L"Compute/SvgfCS.hlsl", L"TemporalCS", log_);
            rtFilter = CreateComputePipeline(L"Compute/SvgfCS.hlsl", L"AtrousCS", log_);
            waterTemporal = CreateComputePipeline(L"Compute/WaterReflectionCS.hlsl", L"WaterReflTemporalCS", log_);
            waterFilter = CreateComputePipeline(L"Compute/WaterReflectionCS.hlsl", L"WaterReflFilterCS", log_);
            cityReflTemporal = CreateComputePipeline(L"Compute/CyberReflCS.hlsl", L"TemporalCS", log_);
            cityReflFilter = CreateComputePipeline(L"Compute/CyberReflCS.hlsl", L"FilterCS", log_);
            restirSpatial = CreateComputePipeline(L"Compute/CyberRestirCS.hlsl", L"SpatialReuseAndFilterCS", log_);
            filterH = CreateComputePipeline(L"Compute/GodRaysCS.hlsl", L"FilterHCS", log_);
            filterV = CreateComputePipeline(L"Compute/GodRaysCS.hlsl", L"FilterVCS", log_);
        }
        if (scene_) scene_->ReloadShaders(*this, log_);
        sky_ = std::move(sky);
        postHud_ = std::move(postHud);
        post_ = std::move(post);
        postWithUi_ = std::move(postUi);
        cloudsCs_ = std::move(clouds);
        atmosphere_ = std::move(atmosphere);
        atmosphereBakePending_ = true;
        fogHistoryValid_ = false;
        godRaysMarch_ = std::move(march);
        godRaysFilterH_ = std::move(filterH);
        godRaysFilterV_ = std::move(filterV);
        optical_ = std::move(optical);
        upscaler_ = std::make_unique<TaauUpscaler>(std::move(taa));
        motionVectorFill_ = std::move(fill);
        vrsRate_ = std::move(rate);
        lightCluster_ = std::move(lightCluster);
        ddgiTrace_ = std::move(ddgiTrace);
        ddgiIrrBlend_ = std::move(ddgiIrrBlend);
        ddgiDistBlend_ = std::move(ddgiDistBlend);
        ddgiBorder_ = std::move(ddgiBorder);
        contactCs_ = std::move(contact);
        waterTemporal_ = std::move(waterTemporal);
        waterFilter_ = std::move(waterFilter);
        rtTrace_ = std::move(rtTrace);
        rtTemporal_ = std::move(rtTemporal);
        rtFilter_ = std::move(rtFilter);
        waterReflCs_ = std::move(waterRefl);
        cityReflTrace_ = std::move(cityReflTrace);
        cityReflTemporal_ = std::move(cityReflTemporal);
        cityReflFilter_ = std::move(cityReflFilter);
        restirInitial_ = std::move(restirInitial);
        restirSpatial_ = std::move(restirSpatial);
        hizFirst_ = std::move(hizFirst);
        hizReduce_ = std::move(hizReduce);
        hasHistory_ = false;
        godRaysActiveLastFrame_ = false;
        log_ << "Shaders ready: " << Utf8(shaders_.Root().c_str()) << '\n';
        psoCache_.Flush();
        success = true;
    } catch (const std::exception& error) {
        log_ << "Shader load failed: " << error.what();
        if (sky_) log_ << " (previous pipeline retained)";
        log_ << '\n';
    }
    const auto dxil = shaders_.TakeCacheStats();
    const auto pso = psoCache_.TakeStats();
    const double milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    log_ << std::format("Shader reload: {:.1f} ms | DXIL cache: {} hits, {} misses | PSO cache: {} hits, {} misses\n",
                        milliseconds, dxil.hits, dxil.misses, pso.hits, pso.misses);
    return success;
}

UINT64 DxContext::Signal() const {
    const UINT64 value = ++nextFence_;
    CheckHr(queue_->Signal(fence_.Get(), value), "Signal graphics fence");
    return value;
}

void DxContext::WaitForFence(UINT64 value) const {
    if (fence_->GetCompletedValue() < value) {
        CheckHr(fence_->SetEventOnCompletion(value, fenceEvent_.Get()), "Wait for graphics fence");
        const DWORD result = WaitForSingleObject(fenceEvent_.Get(), INFINITE);
        if (result != WAIT_OBJECT_0) CheckHr(HRESULT_FROM_WIN32(GetLastError()), "Wait for fence event");
    }
    CheckHr(device_->GetDeviceRemovedReason(), "GPU device status");
}

void DxContext::WaitForGpu() const {
    WaitForFence(Signal());
    copyQueue_.Drain();
    computeQueue_.Drain();
}

FrameTiming FrameTiming::FromSamples(std::span<double> samples) {
    FrameTiming result{};
    if (samples.empty()) return result;
    result.frames = samples.size();
    result.milliseconds = std::accumulate(samples.begin(), samples.end(), 0.0);
    std::sort(samples.begin(), samples.end());
    const auto percentile = [&](size_t percent) {
        return samples[(samples.size() * percent + 99) / 100 - 1];
    };
    result.minMs = samples.front();
    result.p95Ms = percentile(95);
    result.p99Ms = percentile(99);
    result.maxMs = samples.back();
    return result;
}

const char* DxContext::GpuPassName(GpuPass pass) noexcept {
    static constexpr const char* names[] = {
        "Total", "UploadsAndCull", "RayTracingAS", "BoidsCS", "OceanFft", "WakeSimCS",
        "GrassScatterCS", "ParticlesCS", "ZPrepass", "Ddgi", "LightCluster", "ContactShadow", "RayLighting", "CyberRefl", "CyberRestir", "Witch", "PropsFoliage", "PropsOpaque", "Birds",
        "GrassAndFlowers", "Terrain", "CloudsCS", "SkyClouds", "WaterPrepass", "WaterReflection", "Ocean", "RiverLake", "RibbonsAndParticles",
        "MotionVectorFill", "VrsRate", "MotionBlur", "Upscaler", "GodRaysMarch", "GodRaysFilter", "AutoExposure", "Bloom", "LensFlare", "BokehDof", "PostProcess",
        "AtmosphereLuts", "CloudShadow", "CloudComposite", "FroxelFog", "SkyViewLut", "AerialPerspectiveLut", "PreWaterCopy", "WeatherParticleSim", "WeatherParticles", "HiZBuild", "GpuCull", "HiZBuild2", "GpuCull2", "ZPrepass2", "RvtBake", "AsyncCompute"
    };
    static_assert(std::size(names) == GpuPassCount);
    const UINT p = static_cast<UINT>(pass);
    return p < GpuPassCount ? names[p] : "Unknown";
}

void DxContext::BeginGpuPass(ID3D12GraphicsCommandList* commands, UINT frameIndex, GpuPass pass) const {
    if (!timestampHeap_ || (!profileGpu_ && (pass != GpuPass::Total || !TaaEnabled() ||
                                                upscaleQuality_ != UpscaleQuality::Dynamic))) return;
    const UINT query = frameIndex * QueriesPerFrame + 2 * static_cast<UINT>(pass);
    commands->EndQuery(commands->GetType()==D3D12_COMMAND_LIST_TYPE_COMPUTE ? computeQueue_.Queries() : timestampHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, query);
}

void DxContext::EndGpuPass(ID3D12GraphicsCommandList* commands, UINT frameIndex, GpuPass pass) const {
    if (!timestampHeap_ || (!profileGpu_ && (pass != GpuPass::Total || !TaaEnabled() ||
                                                upscaleQuality_ != UpscaleQuality::Dynamic))) return;
    const UINT p = static_cast<UINT>(pass);
    commands->EndQuery(commands->GetType()==D3D12_COMMAND_LIST_TYPE_COMPUTE ? computeQueue_.Queries() : timestampHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, frameIndex * QueriesPerFrame + 2 * p + 1);
    auto& masks = commands->GetType()==D3D12_COMMAND_LIST_TYPE_COMPUTE ? computePassMask_ : framePassMask_;
    masks[frameIndex] |= std::uint64_t{1} << p;
}

void DxContext::CollectTiming(UINT index) {
    if (!frames_[index].timestampPending) return;
    const UINT first = index * QueriesPerFrame;
    const UINT queryCount = profileGpu_ ? QueriesPerFrame : 2u;
    const D3D12_RANGE read{first * sizeof(UINT64), (first + queryCount) * sizeof(UINT64)};
    void* mapped = nullptr;
    CheckHr(timestamps_->Map(0, &read, &mapped), "Map GPU timestamps");
    std::array<UINT64, QueriesPerFrame> ticks;
    std::memcpy(ticks.data(), static_cast<const UINT64*>(mapped) + first, queryCount * sizeof(UINT64));
    constexpr D3D12_RANGE noWrites{0, 0};
    timestamps_->Unmap(0, &noWrites);
    std::array<UINT64,QueriesPerFrame> computeTicks{};
    if (computePassMask_[index]) {
        CheckHr(computeQueue_.Ticks()->Map(0,&read,&mapped),"Map compute timestamps");
        std::memcpy(computeTicks.data(),static_cast<const UINT64*>(mapped)+first,queryCount*sizeof(UINT64));
        computeQueue_.Ticks()->Unmap(0,&noWrites);
        const auto toMs=[](UINT64 tick,UINT64 epoch,UINT64 hz) {
            return (double(tick)-double(epoch))*1000.0/double(hz);
        };
        const UINT aq=2*UINT(GpuPass::AsyncCompute);
        const double begin=computeEpochOffsetMs_+toMs(computeTicks[aq],computeEpoch_,computeQueue_.Frequency());
        const double end=computeEpochOffsetMs_+toMs(computeTicks[aq+1],computeEpoch_,computeQueue_.Frequency());
        double overlap=0;
        for (auto pass : {GpuPass::RayTracingAS,GpuPass::ZPrepass,GpuPass::HiZBuild,GpuPass::GpuCull}) {
            const UINT p=UINT(pass);
            if (!(framePassMask_[index]&(uint64_t{1}<<p))) continue;
            overlap+=std::max(0.0,std::min(end,toMs(ticks[2*p+1],graphicsEpoch_,timestampFrequency_))-
                                  std::max(begin,toMs(ticks[2*p],graphicsEpoch_,timestampFrequency_)));
        }
        prepassOverlapMs_+=overlap;
        overlapFrames_+=overlap>0;
        ++measuredAsyncFrames_;
    }
    frames_[index].timestampPending = false;
    const double msPerTick = 1000.0 / static_cast<double>(timestampFrequency_);
    for (UINT p = 0; p < queryCount / 2; ++p) {
        const auto bit=uint64_t{1}<<p;
        const bool onCompute=(computePassMask_[index]&bit)!=0;
        if (!onCompute && !(framePassMask_[index]&bit)) continue;
        const auto& samples=onCompute ? computeTicks : ticks;
        const UINT64 begin=samples[2*p], end=samples[2*p+1];
        if (end < begin) {
            throw std::runtime_error(std::format("Reversed GPU timestamps for {}", GpuPassName(static_cast<GpuPass>(p))));
        }
        const double ms = static_cast<double>(end - begin) * (onCompute ? 1000.0/static_cast<double>(computeQueue_.Frequency()) : msPerTick);
        if (p == static_cast<UINT>(GpuPass::Total)) {
            const float sample = static_cast<float>(ms);
            emaGpuMs_ = emaGpuMs_ > 0 ? std::lerp(emaGpuMs_, sample, 0.15f) : sample;
        }
        if (!profileGpu_) continue;
        if (p == UINT(GpuPass::RvtBake)) {
            if (frames_[index].warmRvtBake) { warmBakeMs_+=ms; ++warmBakeFrames_; }
            else if (frames_[index].captureRvtBake) {
                captureBakeMs_+=ms;
                maxCaptureBakeMs_=std::max(maxCaptureBakeMs_,ms);
                ++captureBakeFrames_;
            } else {
                flightBakeMs_+=ms;
                maxFlightBakeMs_=std::max(maxFlightBakeMs_,ms);
                overBudgetBakeFrames_+=ms>=.060;
                ++flightBakeFrames_;
            }
        }
        if (p == static_cast<UINT>(GpuPass::Ddgi) && frames_[index].ddgiSteady) {
            steadyDdgi_.milliseconds += ms;
            ++steadyDdgi_.frames;
        }
        // Accumulate the two intervals into a per-frame total without counting the frame twice.
        if (p == UINT(GpuPass::HiZBuild2) || p == UINT(GpuPass::GpuCull2) || p == UINT(GpuPass::ZPrepass2)) {
            const auto main = p == UINT(GpuPass::HiZBuild2) ? GpuPass::HiZBuild :
                              p == UINT(GpuPass::GpuCull2) ? GpuPass::GpuCull : GpuPass::ZPrepass;
            passMilliseconds_[UINT(main)] += ms;
            continue;
        }
        passMilliseconds_[p] += ms;
        ++passCounts_[p];
        if (p == static_cast<UINT>(GpuPass::Total)) frameSamplesMs_.push_back(ms);
    }
}

DxContext::GpuTiming DxContext::TakeGpuTiming(std::vector<double>* allFrameSamplesMs) {
    WaitForGpu();
    for (UINT i = 0; i < BufferCount; ++i) CollectTiming(i);
    if (allFrameSamplesMs) {
        allFrameSamplesMs->insert(allFrameSamplesMs->end(), frameSamplesMs_.begin(), frameSamplesMs_.end());
    }
    const GpuTiming result{FrameTiming::FromSamples(frameSamplesMs_), passMilliseconds_, passCounts_, steadyDdgi_};
    steadyDdgi_ = {};
    frameSamplesMs_.clear();
    passMilliseconds_.fill(0.0);
    passCounts_.fill(0);
    return result;
}

void DxContext::CreateTimingResources() {
    const D3D12_QUERY_HEAP_DESC queries{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, BufferCount * QueriesPerFrame, 0};
    if (asyncQueuesEnabled_) computeQueue_.CreateTiming(device_.Get(),queries.Count);
    CheckHr(queue_->GetTimestampFrequency(&timestampFrequency_), "Read GPU timestamp frequency");
    if (asyncQueuesEnabled_) {
        UINT64 graphicsCpu{},computeCpu{};
        LARGE_INTEGER frequency{};
        QueryPerformanceFrequency(&frequency);
        CheckHr(queue_->GetClockCalibration(&graphicsEpoch_,&graphicsCpu),"Calibrate graphics clock");
        computeQueue_.Calibrate(computeEpoch_,computeCpu);
        computeEpochOffsetMs_=(double(computeCpu)-double(graphicsCpu))*1000.0/double(frequency.QuadPart);
    }
    CheckHr(device_->CreateQueryHeap(&queries, IID_PPV_ARGS(&timestampHeap_)), "Create timestamp queries");
    const auto heap = Heap(D3D12_HEAP_TYPE_READBACK);
    const auto desc = Buffer(queries.Count * sizeof(UINT64));
    CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&timestamps_)), "Create timestamp readback");
}

void DxContext::SetVsync(bool enabled) {
    if (vsync_ == enabled) return;
    if (!capabilities_.dlssFgActive) CheckHr(swapchain_->SetMaximumFrameLatency(enabled ? 1u : 2u), "Update swap chain frame latency");
    vsync_ = enabled;
}

void DxContext::SetMotionBlurStrength(float strength) {
    motionBlurStrength_ = std::clamp(strength, 0.0f, 1.0f);
}

void DxContext::UpdateResolution() {
    const bool temporal = TaaEnabled();
    auto size = temporal ? ComputeRenderResolution(displayWidth_, displayHeight_, upscaleQuality_, dynamicScale_)
                               : RenderResolution{displayWidth_, displayHeight_};
    if (activeUpscaler_ == UpscalerMode::Dlss)
        size = streamline_->DlssSize(size, upscaleQuality_ == UpscaleQuality::Dynamic);
    renderWidth_ = size.width;
    renderHeight_ = size.height;
    const bool dynamic = temporal && upscaleQuality_ == UpscaleQuality::Dynamic;
    renderAllocWidth_ = dynamic ? displayWidth_ : renderWidth_;
    renderAllocHeight_ = dynamic ? displayHeight_ : renderHeight_;
}

void DxContext::SetUpscalerConfig(UpscalerMode mode, UpscaleQuality quality) {
    mode = ResolveUpscaler(mode, capabilities_);
    if (renderWidth_ && activeUpscaler_ == mode && upscaleQuality_ == quality) return;
    const UINT oldW = renderAllocWidth_, oldH = renderAllocHeight_;
    pendingFallback_.reset();
    if (sceneColor_) WaitForGpu();
    if (streamline_) streamline_->FreeDlss();
    if (fsr_) fsr_->ReleaseContext();
    activeUpscaler_ = mode;
    upscaleQuality_ = quality;
    dynamicScale_ = 1.0f;
    emaGpuMs_ = 0.0f;
    ConfigureUpscaler();
    if (sceneColor_ && (renderAllocWidth_ != oldW || renderAllocHeight_ != oldH)) {
        CreateRenderTargets();
    }
    if (queue_ && !timestampHeap_ && mode != UpscalerMode::Off && quality == UpscaleQuality::Dynamic)
        CreateTimingResources();
    hasHistory_ = godRaysActiveLastFrame_ = false;
}

void DxContext::ConfigureUpscaler() {
    if (activeUpscaler_ == UpscalerMode::Dlss &&
        !streamline_->ConfigureDlss(upscaleQuality_, displayWidth_, displayHeight_)) {
        log_ << "DLSS configuration unavailable for this output\n";
        activeUpscaler_ = ResolveUpscaler(UpscalerMode::Fsr3, capabilities_);
    }
    UpdateResolution();
    if (activeUpscaler_ == UpscalerMode::Fsr3 &&
        !fsr_->Configure(renderAllocWidth_, renderAllocHeight_, displayWidth_, displayHeight_,
                         upscaleQuality_ == UpscaleQuality::Dynamic)) {
        activeUpscaler_ = UpscalerMode::Taau;
        log_ << "FSR configuration unavailable for this output\n";
    }
    constexpr const char* names[]{"Off", "TAAU", "FSR 3.1", "DLSS"};
    log_ << std::format("Render resolution: {}x{} -> {}x{} ({})\n", renderWidth_, renderHeight_,
                        displayWidth_, displayHeight_, names[int(activeUpscaler_)]);
}

void DxContext::SetVrsActive(ID3D12GraphicsCommandList* commands, bool enable) const {
    if (!vrsEnabled_ || !commands5_ || commands != commands_.Get()) return;
    const D3D12_SHADING_RATE_COMBINER combiners[]{D3D12_SHADING_RATE_COMBINER_PASSTHROUGH,
                                                 D3D12_SHADING_RATE_COMBINER_OVERRIDE};
    commands5_->RSSetShadingRate(D3D12_SHADING_RATE_1X1, enable ? combiners : nullptr);
    commands5_->RSSetShadingRateImage(enable ? vrsImage_.Get() : nullptr);
}

void DxContext::Resize(UINT width, UINT height) {
    if (!width || !height || (width == displayWidth_ && height == displayHeight_)) return;
    WaitForGpu();
    if (streamline_) {
        streamline_->FreeDlss();
        streamline_->FreeFrameGeneration();
        fgResizeFrame_ = capabilities_.dlssFgActive;
    }
    if (fsr_) fsr_->ReleaseContext();
    for (auto& frame : frames_) {
        frame.backbuffer.Reset();
        frame.fence = 0;
    }
    uiOverlay_.Reset();
    uiStaging_ = {};
    sceneColor_.Reset();
    sceneDepth_.Reset();
    preWaterColor_.Reset();
    preWaterDepth_.Reset();
    sceneNormal_.Reset();
    velocity_.Reset();
    contactShadow_.Reset();
    rtMoments_ = {};
    rtAtrousPing_.Reset();
    waterReflRaw_.Reset();
    waterReflMeta_.Reset();
    waterReflPrevMeta_.Reset();
    waterReflHistory_ = {};
    waterReflFiltered_.Reset();
    rtLightRaw_.Reset();
    rtLightFiltered_.Reset();
    for (auto& history : rtLightHistory_) history.Reset();
    for (auto& history : cloudHistory_) history.Reset();
    for (auto& history : godRaysHistory_) history.Reset();
    bloomDown_ = {};
    bloomUp_ = {};
    luminanceHistogram_.Reset();
    exposureTex_.Reset();
    lensFlare_.Reset();
    dofCoc_.Reset();
    dofColorA_.Reset();
    dofColorB_.Reset();
    godRays_.Reset();
    godRaysRaw_.Reset();
    taaHistory_[0].Reset();
    taaHistory_[1].Reset();
    hasHistory_ = false;
    CheckHr(swapchain_->ResizeBuffers(BufferCount, width, height, backbufferFormat_, swapChainFlags_), "Resize swap chain");
    displayWidth_ = width;
    displayHeight_ = height;
    ConfigureUpscaler();
    CreateTargets();
    if (scene_) scene_->Resize(*this);
    log_ << "Render targets resized: " << displayWidth_ << 'x' << displayHeight_ << '\n';
}

void DxContext::DispatchRenderReducedRes(ID3D12PipelineState* pipeline, ID3D12Resource* output, UINT divisor) {
    DispatchTexture(pipeline, output, (renderWidth_ + divisor - 1) / divisor, (renderHeight_ + divisor - 1) / divisor);
}

void DxContext::DispatchDisplayReducedRes(ID3D12PipelineState* pipeline, ID3D12Resource* output, UINT divisor) {
    DispatchTexture(pipeline, output, (displayWidth_ + divisor - 1) / divisor, (displayHeight_ + divisor - 1) / divisor);
}

void DxContext::DispatchTexture(ID3D12PipelineState* pipeline, ID3D12Resource* output, UINT width, UINT height,
                                D3D12_RESOURCE_STATES idle) {
    DispatchGroups(pipeline, output, (width+7)/8, (height+7)/8, 1, idle);
}

void DxContext::DispatchGroups(ID3D12PipelineState* pipeline, ID3D12Resource* output, UINT x, UINT y, UINT z,
                               D3D12_RESOURCE_STATES idle) {
    Transition(commands_.Get(), output, idle, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
    commands_->SetPipelineState(pipeline);
    commands_->Dispatch(x, y, z);
    Transition(commands_.Get(), output, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, idle);
}

void DxContext::CreateAtmosphereResources() {
    constexpr auto hdr = DXGI_FORMAT_R16G16B16A16_FLOAT;
    constexpr auto rgba8 = DXGI_FORMAT_R8G8B8A8_UNORM;
    atmosTrans_ = CreateComputeTexture(256,64,SRV_AtmosTransmittance,UAV_AtmosTransmittance,L"Atmosphere transmittance");
    atmosMulti_ = CreateComputeTexture(32,32,SRV_AtmosMultiScatter,UAV_AtmosMultiScatter,L"Atmosphere multiple scattering");
    atmosSky_ = CreateComputeTexture(192,108,SRV_AtmosSkyView,UAV_AtmosSkyView,L"Sky view");
    atmosAerial_ = CreateComputeTexture3D(32,32,32,SRV_AtmosAerialLut,UAV_AtmosAerialLut,L"Aerial perspective",hdr);
    cloudShape_ = CreateComputeTexture3D(128,128,128,SRV_CloudShape3D,UAV_CloudShape3D,L"Perlin-Worley cloud shape",rgba8);
    cloudDetail_ = CreateComputeTexture3D(32,32,32,SRV_CloudDetail3D,UAV_CloudDetail3D,L"Worley cloud detail",rgba8);
    cloudShadow_ = CreateComputeTexture(512,512,SRV_CloudShadowMap,UAV_CloudShadowMap,L"Cloud shadows",DXGI_FORMAT_R16G16_FLOAT);
    fogScatter_[0] = CreateComputeTexture3D(160,90,64,SRV_FroxelScatterA,UAV_FroxelScatterA,L"Fog scatter A",hdr);
    fogScatter_[1] = CreateComputeTexture3D(160,90,64,SRV_FroxelScatterB,UAV_FroxelScatterB,L"Fog scatter B",hdr);
    fogIntegrated_ = CreateComputeTexture3D(160,90,64,SRV_FroxelIntegrated,UAV_FroxelIntegrated,L"Integrated fog",hdr);
}

void DxContext::TransferComputeTextures(ID3D12GraphicsCommandList* cmd,D3D12_RESOURCE_STATES before,
                                        D3D12_RESOURCE_STATES after,const FrameConstants& c,bool staticLuts) {
    BarrierBatcher batch(cmd);
    if (staticLuts) {
        for (auto* tex : {atmosTrans_.Get(),atmosMulti_.Get(),cloudShape_.Get(),cloudDetail_.Get()})
            batch.Transition(tex,before,after);
    }
    if (c.atmosPhase4Params.x>.5f) {
        batch.Transition(atmosSky_.Get(),before,after);
        batch.Transition(atmosAerial_.Get(),before,after);
    }
    if (c.atmosPhase4Params.z>.5f) batch.Transition(cloudShadow_.Get(),before,after);
    if (scene_) scene_->TransferComputeTextures(batch,before,after);
    batch.Flush();
}

void DxContext::RecordAsyncCompute(ID3D12GraphicsCommandList* cmd,UINT index,const FrameConstants& c) {
    const bool async=cmd->GetType()==D3D12_COMMAND_LIST_TYPE_COMPUTE;
    constexpr auto common=D3D12_RESOURCE_STATE_COMMON, nonPixel=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    const auto idle=async ? nonPixel : ShaderRead;
    ID3D12DescriptorHeap* heaps[]{resourceHeap_.Get(),samplerHeap_.Get()};
    cmd->SetDescriptorHeaps(2,heaps);
    cmd->SetComputeRootSignature(computeRoot_.Get());
    cmd->SetComputeRootConstantBufferView(FrameCB,ConstantsAddress(index));
    cmd->SetComputeRootDescriptorTable(Samplers,SamplerTable());
    const bool staticLuts=atmosphereBakePending_;
    if (async) {
        BeginGpuPass(cmd,index,GpuPass::AsyncCompute);
        TransferComputeTextures(cmd,common,nonPixel,c,staticLuts);
    }
    if (scene_) scene_->RecordAsyncCompute(*this,cmd,index,c);
    const auto dispatch=[&](ID3D12PipelineState* pso,ID3D12Resource* target,UINT x,UINT y,UINT z) {
        Transition(cmd,target,idle,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        cmd->SetPipelineState(pso);
        cmd->Dispatch(x,y,z);
        Transition(cmd,target,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,idle);
    };
    const auto& p = atmosphere_;
    if (atmosphereBakePending_) {
        dispatch(p.transmittance.Get(), atmosTrans_.Get(), 32,8,1);
        dispatch(p.multiScatter.Get(), atmosMulti_.Get(), 4,4,1);
        dispatch(p.shape.Get(), cloudShape_.Get(), 32,32,32);
        dispatch(p.detail.Get(), cloudDetail_.Get(), 8,8,8);
        atmosphereBakePending_ = false;
    }
    if (c.atmosPhase4Params.x > 0.5f) {
        BeginGpuPass(cmd,index,GpuPass::AtmosphereLuts);
        BeginGpuPass(cmd,index,GpuPass::SkyViewLut);
        dispatch(p.skyView.Get(), atmosSky_.Get(), 24,14,1);
        EndGpuPass(cmd,index,GpuPass::SkyViewLut);
        BeginGpuPass(cmd,index,GpuPass::AerialPerspectiveLut);
        dispatch(p.aerial.Get(), atmosAerial_.Get(), 4,4,1);
        EndGpuPass(cmd,index,GpuPass::AerialPerspectiveLut);
        EndGpuPass(cmd,index,GpuPass::AtmosphereLuts);
    }
    if (c.atmosPhase4Params.z > 0.5f) {
        BeginGpuPass(cmd,index,GpuPass::CloudShadow);
        dispatch(p.shadow.Get(), cloudShadow_.Get(), 64,64,1);
        EndGpuPass(cmd,index,GpuPass::CloudShadow);
    }
    if (async) {
        TransferComputeTextures(cmd,nonPixel,common,c,staticLuts);
        EndGpuPass(cmd,index,GpuPass::AsyncCompute);
        for (UINT pass=0;pass<GpuPassCount;++pass) {
            if (!(computePassMask_[index] & (uint64_t{1}<<pass))) continue;
            const UINT query=index*QueriesPerFrame+2*pass;
            cmd->ResolveQueryData(computeQueue_.Queries(),D3D12_QUERY_TYPE_TIMESTAMP,query,2,
                                  computeQueue_.Ticks(),query*sizeof(UINT64));
        }
    }
}

void DxContext::RecordAtmosphere(UINT index,const FrameConstants& c) {
    auto* cmd=commands_.Get();
    cmd->SetComputeRootSignature(computeRoot_.Get());
    cmd->SetComputeRootConstantBufferView(FrameCB,ConstantsAddress(index));
    cmd->SetComputeRootDescriptorTable(Samplers,SamplerTable());
    const auto& p=atmosphere_;
    if (c.atmosPhase4Params.y > 0.5f) {
        const UINT cur = frameCounter_ & 1;
        const UINT slots[] = {cur ? SRV_FroxelScatterA : SRV_FroxelScatterB, cur ? UAV_FroxelScatterB : UAV_FroxelScatterA,
                              cur ? SRV_FroxelScatterB : SRV_FroxelScatterA, fogHistoryValid_ && c.taaParams.z > 0.5f ? 1u : 0u};
        cmd->SetComputeRoot32BitConstants(PassConstants,4,slots,0);
        BeginGpuPass(cmd,index,GpuPass::FroxelFog);
        DispatchGroups(p.inject.Get(), fogScatter_[cur].Get(), 20,12,16);
        DispatchGroups(p.integrate.Get(), fogIntegrated_.Get(), 20,12,1);
        EndGpuPass(cmd,index,GpuPass::FroxelFog);
    }
    fogHistoryValid_ = c.atmosPhase4Params.y > 0.5f;
}

void DxContext::CreateLightingResources() {
    constexpr UINT clusters = ClusterWidth * ClusterHeight * ClusterDepth;
    clusterGrid_ = StructuredStorage<XMUINT2>(*this, clusters, SRV_ClusterGrid, UAV_ClusterGrid, L"Light clusters", ShaderRead);
    clusterIndices_ = StructuredStorage<UINT>(*this, clusters * ClusterLightLimit, SRV_ClusterIndices, UAV_ClusterIndices,
                                             L"Cluster light indices", ShaderRead);
    if (!dxrEnabled_) return;
    ddgiRays_ = CreateComputeTexture(32, 2048, SRV_DdgiRayBuf, UAV_DdgiRayBuf, L"DDGI radiance and distance");
    const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
    auto desc = ddgiRays_->GetDesc();
    desc.Flags = D3D12_RESOURCE_FLAG_NONE;
    for (auto& saved : ddgiSavedRays_) {
        CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST,
                                                  nullptr, IID_PPV_ARGS(&saved)), "Create DDGI warmup ray storage");
    }
    for (UINT i = 0; i < 3; ++i) {
        ddgiIrradiance_[i] = CreateComputeTexture(640, 320, RenderSlot(SRV_DdgiIrradiance0 + i*2),
            RenderSlot(UAV_DdgiIrradiance0 + i*2), L"DDGI irradiance", DXGI_FORMAT_R16G16B16A16_FLOAT);
        ddgiDistance_[i] = CreateComputeTexture(1024, 512, RenderSlot(SRV_DdgiDistance0 + i*2),
            RenderSlot(UAV_DdgiDistance0 + i*2), L"DDGI distance moments", DXGI_FORMAT_R16G16_FLOAT);
    }
}

void DxContext::RecordLightClusters(UINT index) {
    BeginGpuPass(commands_.Get(), index, GpuPass::LightCluster);
    commands_->SetComputeRootSignature(computeRoot_.Get());
    commands_->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(index));
    constexpr auto uav = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    Transition(commands_.Get(), clusterGrid_.Get(), ShaderRead, uav);
    Transition(commands_.Get(), clusterIndices_.Get(), ShaderRead, uav);
    commands_->SetPipelineState(lightCluster_.Get());
    commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
    commands_->Dispatch(1, 1, ClusterDepth);
    Transition(commands_.Get(), clusterGrid_.Get(), uav, ShaderRead);
    Transition(commands_.Get(), clusterIndices_.Get(), uav, ShaderRead);
    EndGpuPass(commands_.Get(), index, GpuPass::LightCluster);
}

void DxContext::RecordDdgi(UINT index, const DdgiUpdate& update) {
    if (!update.mask) return;
    BeginGpuPass(commands_.Get(), index, GpuPass::Ddgi);
    auto* cmd = commands_.Get();
    cmd->SetComputeRootSignature(computeRoot_.Get());
    const auto dispatch = [&](ID3D12PipelineState* pso, UINT groupsX, UINT groupsY) {
        cmd->SetPipelineState(pso);
        commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
        cmd->Dispatch(groupsX, groupsY, 1);
    };
    const auto pass = [&](UINT cascade) {
        const auto d = update.cascades[cascade].scrollDelta;
        const UINT args[]{cascade, UINT(d.x), UINT(d.y), UINT(d.z), UINT(update.replaceAll)};
        cmd->SetComputeRoot32BitConstants(PassConstants, UINT(std::size(args)), args, 0);
    };
    constexpr auto uav = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    constexpr auto src = D3D12_RESOURCE_STATE_COPY_SOURCE, dst = D3D12_RESOURCE_STATE_COPY_DEST;
    auto* rays = ddgiRays_.Get();
    cmd->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(index) + BufferCount*sizeof(FrameConstants));
    for (UINT i = 0; i < 3; ++i) {
        if (!(update.mask & (1u << i))) continue;
        pass(i);
        Transition(cmd, rays, ShaderRead, uav);
        dispatch(ddgiTrace_.Get(), 1, 1024);
        if (update.replaceAll && i < 2) {
            Transition(cmd, rays, uav, src);
            cmd->CopyResource(ddgiSavedRays_[i].Get(), rays);
            Transition(cmd, rays, src, ShaderRead);
        } else {
            Transition(cmd, rays, uav, ShaderRead);
        }
    }

    cmd->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(index));
    // Consume the resident (last) ray batch first.
    for (int i = 2; i >= 0; --i) {
        if (!(update.mask & (1u << i))) continue;
        pass(UINT(i));
        if (update.replaceAll && i < 2) {
            auto* saved = ddgiSavedRays_[i].Get();
            Transition(cmd, saved, dst, src);
            Transition(cmd, rays, ShaderRead, dst);
            cmd->CopyResource(rays, saved);
            Transition(cmd, rays, dst, ShaderRead);
            Transition(cmd, saved, src, dst);
        }
        auto* irr = ddgiIrradiance_[i].Get();
        auto* dist = ddgiDistance_[i].Get();
        Transition(cmd, irr, ShaderRead, uav);
        Transition(cmd, dist, ShaderRead, uav);
        dispatch(ddgiIrrBlend_.Get(), 2048, 1);
        dispatch(ddgiDistBlend_.Get(), 2048, 1);
        BarrierBatcher interiors(cmd);
        interiors.Uav(irr);
        interiors.Uav(dist);
        interiors.Flush();
        dispatch(ddgiBorder_.Get(), 2048, 1);
        Transition(cmd, irr, uav, ShaderRead);
        Transition(cmd, dist, uav, ShaderRead);
    }
    EndGpuPass(cmd, index, GpuPass::Ddgi);
}

void DxContext::RecordRayLighting(UINT frameIndex, UINT cur, bool contact) {
    commands_->SetComputeRootSignature(computeRoot_.Get());
    commands_->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(frameIndex));
    commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
    if (contact) {
        BeginGpuPass(commands_.Get(), frameIndex, GpuPass::ContactShadow);
        DispatchRenderReducedRes(contactCs_.Get(), contactShadow_.Get(), 1);
        EndGpuPass(commands_.Get(), frameIndex, GpuPass::ContactShadow);
    }
    if (!dxrEnabled_) return;
    BeginGpuPass(commands_.Get(), frameIndex, GpuPass::RayLighting);
    DispatchRenderReducedRes(rtTrace_.Get(), rtLightRaw_.Get(), 2);
    const UINT slots[] = {cur ? SRV_RtLightHistA : SRV_RtLightHistB,
                          cur ? UAV_RtLightHistB : UAV_RtLightHistA,
                          cur ? SRV_RtMomentsA : SRV_RtMomentsB,
                          cur ? UAV_RtMomentsB : UAV_RtMomentsA};
    commands_->SetComputeRoot32BitConstants(PassConstants, 4, slots, 0);
    Transition(commands_.Get(), rtMoments_[cur].Get(), ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    DispatchRenderReducedRes(rtTemporal_.Get(), rtLightHistory_[cur].Get(), 2);
    Transition(commands_.Get(), rtMoments_[cur].Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
    const UINT moments = cur ? SRV_RtMomentsB : SRV_RtMomentsA;
    const auto atrous = [&](RenderSlot src, RenderSlot dst, ID3D12Resource* output, UINT stepSize) {
        const UINT args[]{src, dst, moments, stepSize};
        commands_->SetComputeRoot32BitConstants(PassConstants, 4, args, 0);
        DispatchRenderReducedRes(rtFilter_.Get(), output, 2);
    };
    atrous(cur ? SRV_RtLightHistB : SRV_RtLightHistA, UAV_RtLight, rtLightFiltered_.Get(), 1);
    atrous(SRV_RtLight, UAV_RtAtrousPing, rtAtrousPing_.Get(), 2);
    atrous(SRV_RtAtrousPing, UAV_RtLight, rtLightFiltered_.Get(), 4);
    EndGpuPass(commands_.Get(), frameIndex, GpuPass::RayLighting);

    // Phase 2 Full-Scene DXR Glossy Reflections
    BeginGpuPass(commands_.Get(), frameIndex, GpuPass::CyberRefl);
    const UINT cityReflSlots[]{
        SRV_RtWitchFrame0, RtWitchIndexSlot,
        cur ? SRV_CityReflHistA : SRV_CityReflHistB,
        cur ? UAV_CityReflHistB : UAV_CityReflHistA,
        cur ? SRV_CityReflHistB : SRV_CityReflHistA
    };
    commands_->SetComputeRoot32BitConstants(PassConstants, 5, cityReflSlots, 0);
    Transition(commands_.Get(), cityReflMeta_.Get(), ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    DispatchRenderReducedRes(cityReflTrace_.Get(), cityReflRaw_.Get(), 2);
    Transition(commands_.Get(), cityReflMeta_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
    DispatchRenderReducedRes(cityReflTemporal_.Get(), cityReflHistory_[cur].Get(), 2);
    Transition(commands_.Get(), cityReflPrevMeta_.Get(), ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    DispatchRenderReducedRes(cityReflFilter_.Get(), cityReflFiltered_.Get(), 2);
    Transition(commands_.Get(), cityReflPrevMeta_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
    EndGpuPass(commands_.Get(), frameIndex, GpuPass::CyberRefl);

    // Phase 2 Clustered Compute ReSTIR DI Soft Shadows
    BeginGpuPass(commands_.Get(), frameIndex, GpuPass::CyberRestir);
    const UINT restirSlots[]{
        cur ? SRV_RestirResA : SRV_RestirResB,
        cur ? UAV_RestirResB : UAV_RestirResA,
        cur ? SRV_RestirHistA : SRV_RestirHistB,
        cur ? UAV_RestirHistB : UAV_RestirHistA,
        cur ? SRV_RestirResB : SRV_RestirResA
    };
    commands_->SetComputeRoot32BitConstants(PassConstants, 5, restirSlots, 0);
    Transition(commands_.Get(), restirRes_[cur].Get(), ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    DispatchRenderReducedRes(restirInitial_.Get(), restirRaw_.Get(), 2);
    Transition(commands_.Get(), restirRes_[cur].Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
    Transition(commands_.Get(), restirFiltered_.Get(), ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    DispatchRenderReducedRes(restirSpatial_.Get(), restirHistory_[cur].Get(), 2);
    Transition(commands_.Get(), restirFiltered_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
    EndGpuPass(commands_.Get(), frameIndex, GpuPass::CyberRestir);
}

void DxContext::RecordGodRays(UINT frameIndex, const FrameConstants& constants) {
    (void)constants;
    commands_->SetComputeRootSignature(computeRoot_.Get());
    commands_->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(frameIndex));
    commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
    const bool active = dxrEnabled_;
    if (active) {
        const UINT cur = frameCounter_ & 1u;
        // A skipped frame breaks the correspondence between the camera and the ping-pong texture.
        const UINT prevSrv = godRaysActiveLastFrame_ ? (cur ? SRV_GodRaysHistA : SRV_GodRaysHistB) : 0u;
        const UINT marchSlots[] = {prevSrv, cur ? UAV_GodRaysHistB : UAV_GodRaysHistA};
        commands_->SetComputeRoot32BitConstants(PassConstants, 2, marchSlots, 0);
        BeginGpuPass(commands_.Get(), frameIndex, GpuPass::GodRaysMarch);
        DispatchRenderReducedRes(godRaysMarch_.Get(), godRaysHistory_[cur].Get(), 4);
        EndGpuPass(commands_.Get(), frameIndex, GpuPass::GodRaysMarch);
        BeginGpuPass(commands_.Get(), frameIndex, GpuPass::GodRaysFilter);
        const UINT horizontal[] = {cur ? SRV_GodRaysHistB : SRV_GodRaysHistA, UAV_GodRaysRaw};
        commands_->SetComputeRoot32BitConstants(PassConstants, 2, horizontal, 2);
        DispatchRenderReducedRes(godRaysFilterH_.Get(), godRaysRaw_.Get(), 4);
        const UINT vertical[] = {SRV_GodRaysRaw, UAV_GodRays};
        commands_->SetComputeRoot32BitConstants(PassConstants, 2, vertical, 2);
        DispatchRenderReducedRes(godRaysFilterV_.Get(), godRays_.Get(), 4);
        EndGpuPass(commands_.Get(), frameIndex, GpuPass::GodRaysFilter);
    }
    godRaysActiveLastFrame_ = active;
}

UINT DxContext::RecordPostEffects(UINT frameIndex, UINT resolvedSceneSlot, const FrameConstants& constants) {
    ID3D12DescriptorHeap* heaps[]{resourceHeap_.Get(), samplerHeap_.Get()};
    commands_->SetDescriptorHeaps(2, heaps);
    commands_->SetComputeRootSignature(computeRoot_.Get());
    commands_->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(frameIndex));
    commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
    if (constants.upscaleParams.y > 0.001f) {
        BeginGpuPass(commands_.Get(), frameIndex, GpuPass::MotionBlur);
        commands_->SetComputeRoot32BitConstant(PassConstants, resolvedSceneSlot, 0);
        DispatchDisplayReducedRes(optical_.tileMax.Get(), motionBlurTileMax_.Get(), 16);
        DispatchDisplayReducedRes(optical_.neighborMax.Get(), motionBlurNeighborMax_.Get(), 16);
        DispatchDisplayReducedRes(optical_.blurGather.Get(), motionBlurOut_.Get(), 1);
        resolvedSceneSlot = SRV_MotionBlurOut;
        EndGpuPass(commands_.Get(), frameIndex, GpuPass::MotionBlur);
    }
    if (constants.postOpticalA.x > 0.5f) {
        BeginGpuPass(commands_.Get(), frameIndex, GpuPass::AutoExposure);
        D3D12_RESOURCE_BARRIER sync{};
        sync.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        sync.UAV.pResource = luminanceHistogram_.Get();
        // Synchronize the preceding frame's AdaptCS read before clearing the same buffer.
        commands_->ResourceBarrier(1, &sync);
        commands_->SetPipelineState(optical_.clearHistogram.Get());
        commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
        commands_->Dispatch(1, 1, 1);
        commands_->ResourceBarrier(1, &sync);
        commands_->SetComputeRoot32BitConstant(PassConstants, resolvedSceneSlot, 0);
        commands_->SetPipelineState(optical_.histogram.Get());
        commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
        commands_->Dispatch((displayWidth_ + 31) / 32, (displayHeight_ + 31) / 32, 1);
        commands_->ResourceBarrier(1, &sync);
        Transition(commands_.Get(), exposureTex_.Get(), ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        commands_->SetPipelineState(optical_.adapt.Get());
        commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
        commands_->Dispatch(1, 1, 1);
        Transition(commands_.Get(), exposureTex_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
        EndGpuPass(commands_.Get(), frameIndex, GpuPass::AutoExposure);
    }
    BeginGpuPass(commands_.Get(), frameIndex, GpuPass::Bloom);
    const auto bloomPass = [&](ID3D12PipelineState* pipeline, UINT input, UINT output, UINT current,
                               UINT level, UINT flags, ID3D12Resource* target) {
        struct { UINT input, output, current, level, flags; float radius; } args{input, output, current, level, flags, 1.25f};
        commands_->SetComputeRoot32BitConstants(PassConstants, 6, &args, 0);
        DispatchDisplayReducedRes(pipeline, target, 2u << level);
    };
    bloomPass(optical_.prefilter.Get(), resolvedSceneSlot, UAV_BloomDown0, 0, 0, 0, bloomDown_[0].Get());
    for (UINT i = 1; i < bloomDown_.size(); ++i)
        bloomPass(optical_.downsample.Get(), SRV_BloomDown0 + i - 1, UAV_BloomDown0 + i, 0, i,
                  i == 1 ? 1u : 0u, bloomDown_[i].Get());
    for (int i = 4; i >= 0; --i)
        bloomPass(optical_.upsample.Get(), i == 4 ? SRV_BloomDown5 : SRV_BloomUp0 + i + 1,
                  UAV_BloomUp0 + i, SRV_BloomDown0 + i, i, 0, bloomUp_[i].Get());
    EndGpuPass(commands_.Get(), frameIndex, GpuPass::Bloom);
    if (constants.postOpticalB.x > 0.001f) {
        BeginGpuPass(commands_.Get(), frameIndex, GpuPass::LensFlare);
        commands_->SetComputeRoot32BitConstant(PassConstants,SRV_BloomDown3,0);
        DispatchDisplayReducedRes(optical_.flare.Get(), lensFlare_.Get(), 4);
        EndGpuPass(commands_.Get(), frameIndex, GpuPass::LensFlare);
    }
    if (constants.postOpticalB.y > 0.01f) {
        BeginGpuPass(commands_.Get(), frameIndex, GpuPass::BokehDof);
        commands_->SetComputeRoot32BitConstant(PassConstants, resolvedSceneSlot, 0);
        DispatchDisplayReducedRes(optical_.coc.Get(), dofCoc_.Get(), 2);
        DispatchDisplayReducedRes(optical_.gather.Get(), dofColorA_.Get(), 2);
        DispatchDisplayReducedRes(optical_.tent.Get(), dofColorB_.Get(), 2);
        EndGpuPass(commands_.Get(), frameIndex, GpuPass::BokehDof);
    }
    return resolvedSceneSlot;
}

void DxContext::UploadOverlay(UINT frameIndex, const UiOverlayFrame& overlay) {
    if (overlay.width != displayWidth_ || overlay.height != displayHeight_ || overlay.rowPitch < displayWidth_ * 4 || !overlay.bgraPremul)
        throw std::invalid_argument("Invalid UI bitmap dimensions or stride");
    constexpr auto readState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    if (!uiOverlay_) {
        const auto desc = Texture(displayWidth_, displayHeight_, DXGI_FORMAT_B8G8R8A8_UNORM, D3D12_RESOURCE_FLAG_NONE);
        const auto heap = Heap(D3D12_HEAP_TYPE_DEFAULT);
        CheckHr(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, readState, nullptr,
            IID_PPV_ARGS(&uiOverlay_)), "Create UI overlay");
        uiOverlay_->SetName(L"DirectWrite glass overlay");
        device_->CreateShaderResourceView(uiOverlay_.Get(), nullptr, CpuSlot(SRV_UiOverlay));
        UINT64 bytes = 0;
        device_->GetCopyableFootprints(&desc, 0, 1, 0, &uiFootprint_, nullptr, nullptr, &bytes);
        for (auto& staging : uiStaging_) staging = CreateUploadBuffer(bytes);
    }
    // Render has already waited for this backbuffer's fence. Other frames have independent staging.
    auto* staging = uiStaging_[frameIndex].Get();
    void* data = nullptr;
    constexpr D3D12_RANGE noRead{0, 0};
    CheckHr(staging->Map(0, &noRead, &data), "Map UI staging");
    for (UINT y = 0; y < displayHeight_; ++y) {
        std::memcpy(static_cast<std::byte*>(data) + size_t{y} * uiFootprint_.Footprint.RowPitch,
                    overlay.bgraPremul + size_t{y} * overlay.rowPitch, size_t{displayWidth_} * 4);
    }
    staging->Unmap(0, nullptr);
    D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
    src.pResource = staging;
    src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint = uiFootprint_;
    dst.pResource = uiOverlay_.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    Transition(commands_.Get(), uiOverlay_.Get(), readState, D3D12_RESOURCE_STATE_COPY_DEST);
    commands_->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    Transition(commands_.Get(), uiOverlay_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, readState);
    ++uiUploads_;
}

void DxContext::BeginFrame() {
    if (streamline_) streamline_->BeginFrame();
}
void DxContext::EndSimulation() {
    if (streamline_) streamline_->EndSimulation();
}
void DxContext::SetReflexMode(ReflexMode mode) {
    if (streamline_) streamline_->SetReflex(mode);
}
std::string DxContext::ReflexLatencySummary() const {
    return streamline_ ? streamline_->LatencySummary() : "Reflex unavailable";
}

bool DxContext::Render(const FrameConstants& constants, const std::filesystem::path& capture,
                       const UiOverlayFrame& overlay, bool preparingCapture) {
    if (pendingFallback_) SetUpscalerConfig(*pendingFallback_, upscaleQuality_);
    if (streamline_) streamline_->BeginSubmit();
    if (frameLatencyWaitable_.IsValid()) WaitForSingleObjectEx(frameLatencyWaitable_.Get(), 1000, TRUE);
    const UINT index = swapchain_->GetCurrentBackBufferIndex();
    auto& frame = frames_[index];
    WaitForFence(frame.fence);
    CollectTiming(index);
    framePassMask_[index] = computePassMask_[index] = 0;
    const size_t offset = index * sizeof(FrameConstants);
    FrameConstants c = constants;
    c.postOpticalC.y = hdrActive_ ? 1.0f : 0.0f;
    c.postOpticalC.z = hdrMaxNits_;
    c.postOpticalC.w = 220.0f;
    if (TaaEnabled() && upscaleQuality_ == UpscaleQuality::Dynamic && emaGpuMs_ > 0 && frameCounter_ % 8 == 0) {
        const UINT oldW = renderWidth_, oldH = renderHeight_;
        dynamicScale_ = UpdateDynamicScale(dynamicScale_, emaGpuMs_, 1000.0f / 60);
        UpdateResolution();
        if (oldW != renderWidth_ || oldH != renderHeight_) {
            hasHistory_ = false;
            if (profileGpu_) log_ << std::format("DRS: {}x{} -> {}x{} (GPU EMA {:.3f} ms)\n",
                renderWidth_, renderHeight_, displayWidth_, displayHeight_, emaGpuMs_);
        }
    }
    c.screenSize = {float(renderWidth_), float(renderHeight_)};
    c.invScreenSize = {1.0f / renderWidth_, 1.0f / renderHeight_};
    c.displayMetrics = {float(displayWidth_), float(displayHeight_), 1.0f / displayWidth_, 1.0f / displayHeight_};
    c.renderAllocMetrics = {float(renderAllocWidth_), float(renderAllocHeight_),
                            c.screenSize.x / renderAllocWidth_, c.screenSize.y / renderAllocHeight_};
    const auto jitter = TaaEnabled() ? ComputeHaltonJitter(frameCounter_, ComputeJitterPhaseCount(renderWidth_, displayWidth_))
                                     : XMFLOAT2{};
    const float jxNdc = 2.0f * jitter.x * c.invScreenSize.x;
    const float jyNdc = -2.0f * jitter.y * c.invScreenSize.y;
    c.viewProjNoJitter = constants.viewProj;
    c.invViewProjNoJitter = constants.invViewProj;
    const auto unjittered = XMLoadFloat4x4(&constants.viewProj);
    const auto clipJitter = XMMatrixTranslation(jxNdc, jyNdc, 0.0f);
    XMStoreFloat4x4(&c.viewProj, unjittered * clipJitter);
    // Invert projection and view separately so distant world origins do not enter the camera basis.
    const auto inverseProjection = XMMatrixInverse(nullptr, XMLoadFloat4x4(&constants.proj) * clipJitter);
    const auto inverseView = XMMatrixInverse(nullptr, XMLoadFloat4x4(&constants.view));
    XMStoreFloat4x4(&c.invViewProj, inverseProjection * inverseView);
    const float camDx = constants.cameraPos.x - prevCameraPos_.x;
    const float camDy = constants.cameraPos.y - prevCameraPos_.y;
    const float camDz = constants.cameraPos.z - prevCameraPos_.z;
    const float camDeltaSq = camDx * camDx + camDy * camDy + camDz * camDz;
    const bool historyValid = hasHistory_ && (constants.renderParams.x != 0.0f) && (camDeltaSq <= 3600.0f);
    const UINT hizW = std::bit_floor(std::min(renderWidth_,2048u)), hizH = std::bit_floor(std::min(renderHeight_,1024u));
    const UINT hizMips = std::min(10,std::bit_width(std::max(hizW,hizH)));
    c.hizParams = {float(hizW),float(hizH),float(hizMips),float(historyValid && hizValid_)};
    c.prevViewProjNoJitter = historyValid ? prevViewProjNoJitter_ : constants.viewProj;
    c.upscaleParams = {TaaEnabled() ? ComputeMipLodBias(renderWidth_, displayWidth_) : 0, motionBlurStrength_,
                       historyValid ? prevWindSpin_ : c.windParams.z, historyValid ? prevTime_ : c.time};
    const auto previousJitter = historyValid ? prevJitter_ : jitter;
    c.jitterParams = {jitter.x, jitter.y, previousJitter.x, previousJitter.y};
    c.renderParams.z = debugMv_ ? 1.0f : 0.0f;
    c.renderParams.w = historyValid ? prevWindEnergy_ : c.windEnergy;
    c.taaParams = {jxNdc, jyNdc, historyValid ? 1.0f : 0.0f, static_cast<float>(frameCounter_ & 63u)};
    c.prevWitchPos = {
        historyValid ? prevWitchPos_.x : constants.witchPos.x,
        historyValid ? prevWitchPos_.y : constants.witchPos.y,
        historyValid ? prevWitchPos_.z : constants.witchPos.z,
        TaaEnabled() ? 1.0f : 0.0f
    };
    const bool generating = capabilities_.dlssFgActive && !fgResizeFrame_ && !overlay.visible && capture.empty();
    fgResizeFrame_ = false;
    if (generating) c.upscaleParams.y *= 0.5f;
    if (streamline_) {
        streamline_->SetFrameGeneration(generating, upscaleQuality_ == UpscaleQuality::Dynamic, displayWidth_, displayHeight_);
        streamline_->Constants(c);
    }
    const auto oldCells = ddgiSchedule_.cells;
    c.rtPhase3Params.x = (dxrEnabled_ && scene_ && c.rtPhase3Params.x > 0.5f) ? 1.f : 0.f;
    const auto ddgi = ScheduleDdgi(ddgiSchedule_, c.cameraPos, frameCounter_, c.rtPhase3Params.x > 0.5f, historyValid);
    frame.ddgiSteady = ddgi.mask && !ddgi.replaceAll;
    if (ddgi.mask) {
        const auto setOrigins = [](FrameConstants& target, const std::array<XMINT3,3>& cells, bool reset) {
            XMFLOAT4* origins[]{&target.ddgiOrigin0, &target.ddgiOrigin1, &target.ddgiOrigin2};
            XMFLOAT4* scrolls[]{&target.ddgiScroll0, &target.ddgiScroll1, &target.ddgiScroll2};
            for (unsigned i = 0; i < 3; ++i) {
                const float s = DdgiSpacings[i];
                const auto cell = cells[i];
                *origins[i] = {cell.x*s, cell.y*s, cell.z*s, s};
                *scrolls[i] = {float(cell.x), float(cell.y), float(cell.z), reset ? 1.f : 0.f};
            }
        };
        FrameConstants trace = c;
        trace.rtPhase3Params.x = ddgi.hasBounceHistory ? 1.f : 0.f;
        setOrigins(trace, oldCells, false);
        std::memcpy(mappedConstants_ + offset + BufferCount*sizeof(FrameConstants), &trace, sizeof(trace));
        setOrigins(c, ddgiSchedule_.cells, ddgi.replaceAll);
    }
    const float sharpening = c.gradeMisc.y;
    if (activeUpscaler_ == UpscalerMode::Fsr3 || activeUpscaler_ == UpscalerMode::Dlss) c.gradeMisc.y = 0;
    std::memcpy(mappedConstants_ + offset, &c, sizeof(c));
    c.gradeMisc.y = sharpening; // FSR RCAS reads the CPU copy.
    CheckHr(frame.allocator->Reset(), "Reset frame allocator");
    ID3D12DescriptorHeap* heaps[]{resourceHeap_.Get(),samplerHeap_.Get()};
    const bool streaming=scene_ && scene_->HasStreamingUploads();
    const bool staticLuts=atmosphereBakePending_;
    if (asyncQueuesEnabled_) {
        CheckHr(graphicsRelease_->Reset(frame.allocator.Get(),nullptr),"Record graphics release");
        BeginGpuPass(graphicsRelease_.Get(),index,GpuPass::Total);
        TransferComputeTextures(graphicsRelease_.Get(),ShaderRead,D3D12_RESOURCE_STATE_COMMON,c,staticLuts);
        if (streaming) {
            // One allocator can record only one open list at a time. Collect these
            // acquisitions during release, then emit them when its list is closed.
            BarrierBatcher acquire(graphicsAcquire_.Get());
            scene_->FlushStreamingUploadsAsync(graphicsRelease_.Get(),copyQueue_.Begin(index),acquire,index);
            CheckHr(graphicsRelease_->Close(),"Close graphics release");
            CheckHr(graphicsAcquire_->Reset(frame.allocator.Get(),nullptr),"Record graphics acquire");
            acquire.Flush();
            CheckHr(graphicsAcquire_->Close(),"Close graphics acquire");
        } else {
            CheckHr(graphicsRelease_->Close(),"Close graphics release");
        }
        RecordAsyncCompute(computeQueue_.Begin(index),index,c);
        commands_=graphicsPrepass_;
        commands5_=prepassVrs_;
    }
    CheckHr(commands_->Reset(frame.allocator.Get(),sky_.Get()),"Reset graphics list");
    commands_->SetDescriptorHeaps(2,heaps);
    if (!asyncQueuesEnabled_) {
        BeginGpuPass(commands_.Get(),index,GpuPass::Total);
        if (streaming) scene_->FlushStreamingUploadsDirect(commands_.Get(),index);
        RecordAsyncCompute(commands_.Get(),index,c);
    }
    if (scene_) scene_->RecordCompute(*this,commands_.Get(),index,c);
    commands_->SetGraphicsRootSignature(root_.Get());
    commands_->SetGraphicsRootConstantBufferView(FrameCB, ConstantsAddress(index));
    commands_->SetGraphicsRootDescriptorTable(Samplers, SamplerTable());
    const D3D12_VIEWPORT renderViewport{0.0f, 0.0f, static_cast<float>(renderWidth_), static_cast<float>(renderHeight_),
                                 0.0f, 1.0f};
    const D3D12_RECT renderScissor{0, 0, static_cast<LONG>(renderWidth_), static_cast<LONG>(renderHeight_)};
    commands_->RSSetViewports(1, &renderViewport);
    commands_->RSSetScissorRects(1, &renderScissor);
    commands_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    auto rtv = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
    const D3D12_CPU_DESCRIPTOR_HANDLE hdr = SceneRtv();
    const auto depth = SceneDsv();
    const auto readOnlyDepth = SceneReadOnlyDsv();
    BarrierBatcher prepassBarriers(commands_.Get());
    const UINT cur = frameCounter_ & 1u;
    prepassBarriers.Transition(sceneNormal_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    prepassBarriers.Transition(velocity_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    prepassBarriers.Transition(sceneDepth_.Get(), ShaderRead, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    prepassBarriers.Transition(witchMask_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    prepassBarriers.Transition(cityRoughness_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    prepassBarriers.Flush();
    commands_->ClearRenderTargetView(WitchMaskRtv(), NormalClear, 0, nullptr);
    commands_->ClearRenderTargetView(CityRoughnessRtv(), CityRoughClear, 0, nullptr);
    commands_->ClearRenderTargetView(NormalRtv(), NormalClear, 0, nullptr);
    commands_->ClearRenderTargetView(VelocityRtv(), VelocityClear, 0, nullptr);
    commands_->ClearDepthStencilView(depth, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr);
    BeginGpuPass(commands_.Get(), index, GpuPass::ZPrepass);
    if (scene_) scene_->RecordZPrepass(*this, commands_.Get(), index);
    EndGpuPass(commands_.Get(), index, GpuPass::ZPrepass);
    if (scene_ && c.phase5Params.x > .5f) {
        const auto buildDepth = [&](GpuPass pass) {
            BeginGpuPass(commands_.Get(),index,pass);
            commands_->OMSetRenderTargets(0,nullptr,FALSE,nullptr);
            Transition(commands_.Get(),sceneDepth_.Get(),D3D12_RESOURCE_STATE_DEPTH_WRITE,ShaderRead);
            BuildHiZ(index,hizW,hizH,hizMips);
            Transition(commands_.Get(),sceneDepth_.Get(),ShaderRead,D3D12_RESOURCE_STATE_DEPTH_WRITE);
            EndGpuPass(commands_.Get(),index,pass);
        };
        buildDepth(GpuPass::HiZBuild);
        if (c.hizParams.w > .5f) {
            BeginGpuPass(commands_.Get(),index,GpuPass::GpuCull2);
            scene_->RecoverOccludedProps(*this,commands_.Get(),index);
            EndGpuPass(commands_.Get(),index,GpuPass::GpuCull2);
            // The indirect argument buffer also holds a 64-bit nonzero recovery predicate.
            commands_->SetPredication(scene_->RecoveryPredicate(),RecoveryPredicateOffset,D3D12_PREDICATION_OP_EQUAL_ZERO);
            BeginGpuPass(commands_.Get(),index,GpuPass::ZPrepass2);
            scene_->DrawRecoveredDepth(*this,commands_.Get());
            EndGpuPass(commands_.Get(),index,GpuPass::ZPrepass2);
            buildDepth(GpuPass::HiZBuild2);
            commands_->SetPredication(nullptr,0,D3D12_PREDICATION_OP_EQUAL_ZERO);
        }
        hizValid_ = true;
    } else hizValid_ = false;
    commands_->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
    prepassBarriers.Transition(sceneNormal_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    prepassBarriers.Transition(velocity_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    prepassBarriers.Transition(sceneDepth_.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, DepthShaderRead);
    prepassBarriers.Transition(witchMask_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    prepassBarriers.Transition(cityRoughness_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    prepassBarriers.Flush();
    if (asyncQueuesEnabled_) {
        CheckHr(commands_->Close(),"Close graphics prepass");
        commands_=graphicsShading_;
        commands5_=shadingVrs_;
        CheckHr(commands_->Reset(frame.allocator.Get(),nullptr),"Begin graphics shading");
        commands_->SetDescriptorHeaps(2,heaps);
        TransferComputeTextures(commands_.Get(),D3D12_RESOURCE_STATE_COMMON,ShaderRead,c,staticLuts);
        commands_->SetGraphicsRootSignature(root_.Get());
        commands_->SetGraphicsRootConstantBufferView(FrameCB,ConstantsAddress(index));
        commands_->SetGraphicsRootDescriptorTable(Samplers,SamplerTable());
        commands_->RSSetViewports(1,&renderViewport);
        commands_->RSSetScissorRects(1,&renderScissor);
        commands_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }
    BarrierBatcher batch(commands_.Get());
    if (scene_) {
        frame.captureRvtBake=preparingCapture || !capture.empty();
        scene_->RecordRvt(*this,commands_.Get(),index,c,frame.captureRvtBake);
        frame.warmRvtBake=scene_->WarmRvtBake();
        RecordDdgi(index,ddgi);
        RecordLightClusters(index);
    }
    RecordAtmosphere(index,c);
    if (vrsEnabled_ && commands5_) {
        BeginGpuPass(commands_.Get(), index, GpuPass::VrsRate);
        commands_->SetComputeRootSignature(computeRoot_.Get());
        commands_->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(index));
        commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
        const UINT args[]{previousResolvedSlot_, vrsTileSize_, historyValid ? 1u : 0u};
        commands_->SetComputeRoot32BitConstants(PassConstants, 3, args, 0);
        DispatchTexture(vrsRate_.Get(), vrsImage_.Get(), (renderWidth_ + vrsTileSize_ - 1) / vrsTileSize_,
                        (renderHeight_ + vrsTileSize_ - 1) / vrsTileSize_, D3D12_RESOURCE_STATE_SHADING_RATE_SOURCE);
        EndGpuPass(commands_.Get(), index, GpuPass::VrsRate);
    }
    if (dxrEnabled_ || c.rtPhase3Params.y > 0.5f) RecordRayLighting(index, cur, c.rtPhase3Params.y > 0.5f);

    Transition(commands_.Get(), sceneColor_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    commands_->OMSetRenderTargets(1, &hdr, FALSE, &readOnlyDepth);
    if (scene_) scene_->Record(*this, commands_.Get(), index);
    batch.Transition(sceneDepth_.Get(), DepthShaderRead, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    batch.Transition(velocity_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    batch.Flush();
    const D3D12_CPU_DESCRIPTOR_HANDLE birdsTargets[]{hdr, VelocityRtv()};
    commands_->OMSetRenderTargets(2, birdsTargets, FALSE, &depth);
    if (scene_) scene_->RecordBirds(*this, commands_.Get(), index);
    commands_->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
    batch.Transition(sceneDepth_.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, DepthShaderRead);
    batch.Transition(velocity_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    batch.Flush();
    commands_->SetGraphicsRootSignature(root_.Get());
    commands_->SetGraphicsRootConstantBufferView(FrameCB, ConstantsAddress(index));
    commands_->SetGraphicsRootDescriptorTable(Samplers, SamplerTable());
    commands_->RSSetViewports(1, &renderViewport);
    commands_->RSSetScissorRects(1, &renderScissor);
    commands_->OMSetRenderTargets(1, &hdr, FALSE, &readOnlyDepth);
    BeginGpuPass(commands_.Get(), index, GpuPass::SkyClouds);
    SetVrsActive(commands_.Get(), true);
    commands_->SetPipelineState(sky_.Get());
    commands_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commands_->DrawInstanced(3, 1, 0, 0);
    SetVrsActive(commands_.Get(), false);
    EndGpuPass(commands_.Get(), index, GpuPass::SkyClouds);
    commands_->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
    BeginGpuPass(commands_.Get(), index, GpuPass::CloudsCS);
    commands_->SetComputeRootSignature(computeRoot_.Get());
    commands_->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(index));
    commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
    const UINT cloudSlots[] = {cur ? SRV_CloudHistA : SRV_CloudHistB, cur ? UAV_CloudHistB : UAV_CloudHistA,
                               cur ? SRV_CloudDepthA : SRV_CloudDepthB, cur ? UAV_CloudDepthB : UAV_CloudDepthA};
    commands_->SetComputeRoot32BitConstants(PassConstants, 4, cloudSlots, 0);
    Transition(commands_.Get(), cloudDepth_[cur].Get(), ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    DispatchRenderReducedRes(cloudsCs_.Get(), cloudHistory_[cur].Get(), 2);
    Transition(commands_.Get(), cloudDepth_[cur].Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
    EndGpuPass(commands_.Get(), index, GpuPass::CloudsCS);

    BeginGpuPass(commands_.Get(), index, GpuPass::CloudComposite);
    commands_->OMSetRenderTargets(1, &hdr, FALSE, nullptr);
    const UINT compositeSlots[]{cur ? SRV_CloudHistB : SRV_CloudHistA, cur ? SRV_CloudDepthB : SRV_CloudDepthA};
    commands_->SetGraphicsRoot32BitConstants(PassConstants, 2, compositeSlots, 0);
    commands_->SetGraphicsRootDescriptorTable(Samplers, SamplerTable());
    commands_->SetPipelineState(atmosphere_.composite.Get());
    commands_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commands_->DrawInstanced(3, 1, 0, 0);
    EndGpuPass(commands_.Get(), index, GpuPass::CloudComposite);
    commands_->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
    BeginGpuPass(commands_.Get(), index, GpuPass::PreWaterCopy);
    batch.Transition(sceneColor_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    batch.Transition(sceneDepth_.Get(), DepthShaderRead, D3D12_RESOURCE_STATE_COPY_SOURCE);
    batch.Transition(preWaterColor_.Get(), ShaderRead, D3D12_RESOURCE_STATE_COPY_DEST);
    batch.Transition(preWaterDepth_.Get(), ShaderRead, D3D12_RESOURCE_STATE_COPY_DEST);
    batch.Flush();
    commands_->CopyResource(preWaterColor_.Get(), sceneColor_.Get());
    commands_->CopyResource(preWaterDepth_.Get(), sceneDepth_.Get());
    batch.Transition(preWaterColor_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, ShaderRead);
    batch.Transition(preWaterDepth_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, ShaderRead);
    batch.Transition(sceneColor_.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    batch.Transition(sceneDepth_.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    batch.Flush();
    EndGpuPass(commands_.Get(), index, GpuPass::PreWaterCopy);
    Transition(commands_.Get(), sceneNormal_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const auto normal = NormalRtv();
    commands_->ClearRenderTargetView(normal, NormalClear, 0, nullptr);
    batch.Transition(velocity_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    batch.Transition(reactiveMask_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    batch.Transition(witchMask_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    batch.Flush();
    commands_->ClearRenderTargetView(ReactiveRtv(), NormalClear, 0, nullptr);
    const D3D12_CPU_DESCRIPTOR_HANDLE waterTargets[]{normal, VelocityRtv(), ReactiveRtv(), WitchMaskRtv()};
    commands_->OMSetRenderTargets(4, waterTargets, FALSE, &depth);
    BeginGpuPass(commands_.Get(), index, GpuPass::WaterPrepass);
    if (scene_) scene_->RecordWaterPrepass(*this, commands_.Get(), index);
    EndGpuPass(commands_.Get(), index, GpuPass::WaterPrepass);
    commands_->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
    batch.Transition(velocity_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    batch.Transition(reactiveMask_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    batch.Transition(witchMask_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    batch.Transition(sceneNormal_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    batch.Transition(sceneDepth_.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, DepthShaderRead);
    batch.Flush();

    if (dxrEnabled_) {
        BeginGpuPass(commands_.Get(), index, GpuPass::WaterReflection);
        commands_->SetComputeRootSignature(computeRoot_.Get());
        commands_->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(index));
        commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
        const UINT slots[]{SRV_RtWitchFrame0, RtWitchIndexSlot, cur ? SRV_WaterReflHistA : SRV_WaterReflHistB,
                           cur ? UAV_WaterReflHistB : UAV_WaterReflHistA, cur ? SRV_WaterReflHistB : SRV_WaterReflHistA};
        commands_->SetComputeRoot32BitConstants(PassConstants, 5, slots, 0);
        Transition(commands_.Get(), waterReflMeta_.Get(), ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        DispatchRenderReducedRes(waterReflCs_.Get(), waterReflRaw_.Get(), 2);
        Transition(commands_.Get(), waterReflMeta_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
        DispatchRenderReducedRes(waterTemporal_.Get(), waterReflHistory_[cur].Get(), 2);
        Transition(commands_.Get(), waterReflPrevMeta_.Get(), ShaderRead, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        DispatchRenderReducedRes(waterFilter_.Get(), waterReflFiltered_.Get(), 2);
        Transition(commands_.Get(), waterReflPrevMeta_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, ShaderRead);
        EndGpuPass(commands_.Get(), index, GpuPass::WaterReflection);
    }
    RecordGodRays(index, c);
    commands_->SetDescriptorHeaps(2, heaps);
    commands_->SetGraphicsRootSignature(root_.Get());
    commands_->SetGraphicsRootConstantBufferView(FrameCB, ConstantsAddress(index));
    commands_->SetGraphicsRootDescriptorTable(Samplers, SamplerTable());
    commands_->RSSetViewports(1, &renderViewport);
    commands_->RSSetScissorRects(1, &renderScissor);
    commands_->OMSetRenderTargets(1, &hdr, FALSE, &readOnlyDepth);
    Transition(commands_.Get(), reactiveMask_.Get(), ShaderRead, D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (scene_) scene_->RecordWater(*this, commands_.Get(), index);
    if (scene_) scene_->RecordAfterSky(*this, commands_.Get(), index);

    commands_->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
    rtv.ptr += SIZE_T{index} * rtvStride_;
    Transition(commands_.Get(), sceneColor_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    Transition(commands_.Get(), sceneDepth_.Get(), DepthShaderRead, ShaderRead);

    Transition(commands_.Get(), reactiveMask_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, ShaderRead);
    commands_->SetComputeRootSignature(computeRoot_.Get());
    commands_->SetComputeRootConstantBufferView(FrameCB, ConstantsAddress(index));
    commands_->SetComputeRootDescriptorTable(Samplers, SamplerTable());
    BeginGpuPass(commands_.Get(), index, GpuPass::MotionVectorFill);
    DispatchRenderReducedRes(motionVectorFill_.Get(), velocity_.Get(), 1);
    EndGpuPass(commands_.Get(), index, GpuPass::MotionVectorFill);

    const UpscaleFrame upscaleFrame{commands_.Get(), c, index, frameCounter_, sceneColor_.Get(), sceneDepth_.Get(),
        velocity_.Get(), reactiveMask_.Get(), upscaledColor_.Get(), taaHistory_[cur].Get(),
        cur ? SRV_TaaHistoryA : SRV_TaaHistoryB, cur ? SRV_TaaHistoryB : SRV_TaaHistoryA,
        cur ? UAV_TaaHistoryB : UAV_TaaHistoryA, resourceHeap_.Get(), samplerHeap_.Get(), computeRoot_.Get(), ConstantsAddress(index)};
    RenderSlot resolvedSlot = SRV_SceneColor;
    if (TaaEnabled()) {
        BeginGpuPass(commands_.Get(), index, GpuPass::TAA);
        Upscaler* selected = upscaler_.get();
        if (activeUpscaler_ == UpscalerMode::Dlss) selected = streamline_.get();
        if (activeUpscaler_ == UpscalerMode::Fsr3) selected = fsr_.get();
        resolvedSlot = selected->Record(upscaleFrame);
        if (resolvedSlot == SRV_SceneColor) {
            if (activeUpscaler_ == UpscalerMode::Dlss) capabilities_.dlssSupported = false;
            if (activeUpscaler_ == UpscalerMode::Fsr3) capabilities_.fsr3Supported = false;
            pendingFallback_ = ResolveUpscaler(activeUpscaler_, capabilities_);
            // Submit a valid display-sized result now. Release the failed provider after this list retires.
            c.taaParams.z = 0;
            std::memcpy(mappedConstants_ + offset + offsetof(FrameConstants, taaParams), &c.taaParams, sizeof(c.taaParams));
            resolvedSlot = upscaler_->Record(upscaleFrame);
        }
        EndGpuPass(commands_.Get(), index, GpuPass::TAA);
    }
    previousResolvedSlot_ = resolvedSlot;
    const UINT resolvedSceneSlot = RecordPostEffects(index, resolvedSlot, c);
    if (overlay.visible && overlay.dirty) UploadOverlay(index, overlay);
    const bool uiVisible = overlay.visible && uiOverlay_;
    if (uiVisible) ++uiComposites_;
    BeginGpuPass(commands_.Get(), index, GpuPass::PostProcess);
    Transition(commands_.Get(), frame.backbuffer.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    commands_->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    commands_->SetPipelineState(uiVisible ? postWithUi_.Get() : post_.Get());
    commands_->SetGraphicsRootSignature(root_.Get());
    commands_->SetGraphicsRootConstantBufferView(FrameCB, ConstantsAddress(index));
    commands_->SetGraphicsRootDescriptorTable(Samplers, SamplerTable());
    auto sceneViews = GpuSlot(SRV_SceneColor);
    commands_->SetGraphicsRootDescriptorTable(SceneViews, sceneViews);
    const bool splitHud = generating && (c.hudParams.x > 0.01f || std::abs(c.approachOrigin.w) > 0.001f);
    const UINT postArgs[] = {resolvedSceneSlot, uiVisible ? 1u : 0u, splitHud ? 1u : 0u};
    commands_->SetGraphicsRoot32BitConstants(PassConstants, 3, postArgs, 0);
    const D3D12_VIEWPORT displayViewport{0.0f, 0.0f, static_cast<float>(displayWidth_), static_cast<float>(displayHeight_),
                                 0.0f, 1.0f};
    const D3D12_RECT displayScissor{0, 0, static_cast<LONG>(displayWidth_), static_cast<LONG>(displayHeight_)};
    commands_->RSSetViewports(1, &displayViewport);
    commands_->RSSetScissorRects(1, &displayScissor);
    commands_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (splitHud) {
        auto hudRtv = SceneRtv();
        hudRtv.ptr += SIZE_T{5} * rtvStride_;
        Transition(commands_.Get(), hudlessColor_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        commands_->OMSetRenderTargets(1, &hudRtv, FALSE, nullptr);
        commands_->DrawInstanced(3, 1, 0, 0);
        commands_->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        Transition(commands_.Get(), hudlessColor_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        commands_->SetPipelineState(postHud_.Get());
    }
    commands_->DrawInstanced(3, 1, 0, 0);
    if (generating && !splitHud) {
        // Keep the swapchain buffers out of persistent SL tags, including during a window resize.
        commands_->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
        Transition(commands_.Get(), frame.backbuffer.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
        Transition(commands_.Get(), hudlessColor_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
        commands_->CopyResource(hudlessColor_.Get(), frame.backbuffer.Get());
        Transition(commands_.Get(), hudlessColor_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        Transition(commands_.Get(), frame.backbuffer.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    }
    EndGpuPass(commands_.Get(), index, GpuPass::PostProcess);
    EndGpuPass(commands_.Get(), index, GpuPass::Total);

    if (framePassMask_[index]) {
        const UINT queryCount = profileGpu_ ? QueriesPerFrame : 2u;
        const UINT first = index * QueriesPerFrame;
        // A contiguous D3D12 resolve requires initialized queries even for skipped passes.
        // Write their slots outside Total and leave their mask bits clear.
        for (UINT p = 0; p < queryCount / 2; ++p) {
            if ((framePassMask_[index] & (std::uint64_t{1} << p)) != 0) continue;
            commands_->EndQuery(timestampHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first + 2 * p);
            commands_->EndQuery(timestampHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first + 2 * p + 1);
        }
        commands_->ResolveQueryData(timestampHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, first, queryCount,
                                    timestamps_.Get(), first * sizeof(UINT64));
        frame.timestampPending = true;
    }
    MotionCapture motionCapture;
    if (!capture.empty() && debugMv_)
        motionCapture.Record(*device_.Get(), *commands_.Get(), velocity_.Get(), sceneDepth_.Get(), witchMask_.Get());
    Screenshot::BackbufferReadback readback;
    auto lastState = D3D12_RESOURCE_STATE_RENDER_TARGET;
    if (!capture.empty()) {
        Transition(commands_.Get(), frame.backbuffer.Get(), lastState, D3D12_RESOURCE_STATE_COPY_SOURCE);
        lastState = D3D12_RESOURCE_STATE_COPY_SOURCE;
        readback = Screenshot::RecordBackbufferCopy(*device_.Get(), *commands_.Get(), *frame.backbuffer.Get());
    }
    Transition(commands_.Get(), frame.backbuffer.Get(), lastState, D3D12_RESOURCE_STATE_PRESENT);
    if (capabilities_.dlssFgActive)
        streamline_->TagPresentation(upscaleFrame, hudlessColor_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    CheckHr(commands_->Close(), "Close graphics command list");
    // Queue both fully recorded graphics segments back-to-back around the compute join. This
    // keeps CPU shading-list recording out of the GPU interval on frames with little prepass work.
    if (asyncQueuesEnabled_) {
        const auto execute=[&](ID3D12CommandList* list){ queue_->ExecuteCommandLists(1,&list); };
        const auto signalReady=[&] {
            CheckHr(queue_->Signal(graphicsReadyFence_.Get(),++graphicsReadyValue_),"Signal graphics handoff");
        };
        execute(graphicsRelease_.Get());
        signalReady();
        if (streaming) {
            copyQueue_.Wait(graphicsReadyFence_.Get(),graphicsReadyValue_);
            CheckHr(queue_->Wait(copyQueue_.Fence(),copyQueue_.Submit()),"Wait for streamed terrain and water");
            execute(graphicsAcquire_.Get());
            signalReady();
        }
        computeQueue_.Wait(graphicsReadyFence_.Get(),graphicsReadyValue_);
        const UINT64 computeDone=computeQueue_.Submit();
        execute(graphicsPrepass_.Get());
        CheckHr(queue_->Wait(computeQueue_.Fence(),computeDone),"Join independent compute before lighting");
    }
    ID3D12CommandList* lists[] = {commands_.Get()};
    queue_->ExecuteCommandLists(1, lists);
    if (streamline_) streamline_->BeginPresent();
    const HRESULT present = vsync_ ? swapchain_->Present(1, 0)
                                   : swapchain_->Present(0, allowTearing_ ? DXGI_PRESENT_ALLOW_TEARING : 0u);
    if (streamline_) streamline_->EndPresent();
    frame.fence = Signal();
    if (readback.buffer) WaitForFence(frame.fence);
    CheckHr(present, "Present swap chain");
    if (readback.buffer) {
        if (debugMv_) motionCapture.Report(renderWidth_, renderHeight_, log_);
        try {
            Screenshot::SaveBackbufferPNG(readback, capture);
            if (scene_ && c.phase5Params.z>.5f) log_ << "Capture RVT resident: " << scene_->ResidentPages() << "/256\n";
        } catch (const std::exception& error) {
            log_ << "Screenshot failed: " << Utf8(capture.native()) << " (" << error.what() << ")\n";
            return false;
        }
        log_ << "WIC screenshot: " << Utf8(capture.c_str()) << " (" << displayWidth_ << 'x' << displayHeight_ << ")\n";
    }
    prevViewProjNoJitter_ = constants.viewProj;
    prevCameraPos_ = constants.cameraPos;
    prevJitter_ = jitter;
    prevWindSpin_ = c.windParams.z;
    prevWindEnergy_ = c.windEnergy;
    prevTime_ = c.time;
    prevWitchPos_ = constants.witchPos;
    hasHistory_ = true;
    ++frameCounter_;
    return true;
}

UINT64 DxContext::ReportValidation() const {
    if (scene_) scene_->ReportStreaming(log_);
    if (warmBakeFrames_) log_ << std::format("RVT warmup: {:.3f} ms average over {} batches\n",
        warmBakeMs_/double(warmBakeFrames_),warmBakeFrames_);
    if (flightBakeFrames_) log_ << std::format("RVT flight: {:.3f} ms average, {:.3f} ms maximum over {} batches\n",
        flightBakeMs_/double(flightBakeFrames_),maxFlightBakeMs_,flightBakeFrames_);
    if (flightBakeFrames_) log_ << std::format("RVT flight batches at or above 0.060 ms: {}/{}\n",
        overBudgetBakeFrames_,flightBakeFrames_);
    if (captureBakeFrames_) log_ << std::format("RVT capture preparation: {:.3f} ms average, {:.3f} ms maximum over {} batches\n",
        captureBakeMs_/double(captureBakeFrames_),maxCaptureBakeMs_,captureBakeFrames_);
    if (measuredAsyncFrames_) log_ << std::format("Calibrated compute overlap with AS/cull/depth: {:.3f} ms/frame, {}/{} frames\n",
        prepassOverlapMs_/double(measuredAsyncFrames_),overlapFrames_,measuredAsyncFrames_);
    ComPtr<IDXGIAdapter3> adapter;
    DXGI_QUERY_VIDEO_MEMORY_INFO memory{};
    if (SUCCEEDED(factory_->EnumAdapterByLuid(device_->GetAdapterLuid(),IID_PPV_ARGS(&adapter))) &&
        SUCCEEDED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&memory)))
        log_ << std::format("Local video memory: {:.1f} MiB used, {:.1f} MiB budget\n",
                            double(memory.CurrentUsage)/1048576,double(memory.Budget)/1048576);
    if (!infoQueue_) {
        log_ << "D3D12 validation: debug layer disabled\n";
        return 0;
    }
    UINT64 warnings = 0, errors = 0;
    const UINT64 count = infoQueue_->GetNumStoredMessagesAllowedByRetrievalFilter();
    for (UINT64 index = 0; index < count; ++index) {
        SIZE_T size = 0;
        CheckHr(infoQueue_->GetMessage(index, nullptr, &size), "Get validation message size");
        std::vector<std::byte> bytes(size);
        auto* message = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
        CheckHr(infoQueue_->GetMessage(index, message, &size), "Read validation message");
        if (message->Severity == D3D12_MESSAGE_SEVERITY_WARNING) {
            ++warnings;
        } else if (message->Severity == D3D12_MESSAGE_SEVERITY_ERROR ||
                   message->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION) {
            ++errors;
        } else {
            continue;
        }
        log_ << "D3D12 [" << message->ID << "] " << message->pDescription << '\n';
    }
    const UINT64 discarded = infoQueue_->GetNumMessagesDiscardedByMessageCountLimit();
    log_ << "D3D12 validation: " << warnings << " warning(s), " << errors << " error(s), "
         << discarded << " discarded message(s)\n";
    return warnings + errors + discarded;
}
}
