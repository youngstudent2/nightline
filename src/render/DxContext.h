#pragma once
#include "../core/Types.h"
#include "../core/Settings.h"
#include "PsoCache.h"
#include "AsyncQueue.h"
#include "DdsLoader.h"
#include "DdgiMath.h"
#include "Upscaler.h"
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wrl/wrappers/corewrappers.h>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <ostream>
#include <span>
#include <vector>

namespace ww {
class StreamlineBackend;
class Fsr3Upscaler;
struct FrameTiming {
    double milliseconds = 0.0;
    UINT64 frames = 0;
    double minMs = 0.0, p95Ms = 0.0, p99Ms = 0.0, maxMs = 0.0;
    [[nodiscard]] double AverageMs() const { return frames ? milliseconds / static_cast<double>(frames) : 0.0; }
    // Sorts samples in place and uses nearest-rank percentiles.
    static FrameTiming FromSamples(std::span<double> samples);
};

struct UiOverlayFrame {
    const std::uint8_t* bgraPremul = nullptr;
    UINT width = 0, height = 0, rowPitch = 0;
    bool visible = false, dirty = false;
};

class DxContext {
public:
    static constexpr UINT RecoveryPredicateOffset = 944u;
    enum class GpuPass : UINT {
        Total, UploadsAndCull, RayTracingAS, BoidsCS, OceanFft, WakeSimCS, GrassScatterCS, ParticlesCS,
        ZPrepass, Ddgi, LightCluster, ContactShadow, RayLighting, CyberRefl, CyberRestir, Witch, PropsFoliage, PropsOpaque, Birds, GrassAndFlowers, Terrain, CloudsCS, SkyClouds,
        WaterPrepass, WaterReflection, Ocean, RiverLake,
        RibbonsAndParticles, MotionVectorFill, VrsRate, MotionBlur, TAA, GodRaysMarch, GodRaysFilter, AutoExposure, Bloom, LensFlare, BokehDof, PostProcess, AtmosphereLuts, CloudShadow, CloudComposite, FroxelFog, SkyViewLut, AerialPerspectiveLut, PreWaterCopy, WeatherParticleSim, WeatherParticles, HiZBuild, GpuCull, HiZBuild2, GpuCull2, ZPrepass2, RvtBake, AsyncCompute, Count
    };
    static constexpr UINT GpuPassCount = static_cast<UINT>(GpuPass::Count);
    static const char* GpuPassName(GpuPass pass) noexcept;
    void BeginGpuPass(ID3D12GraphicsCommandList* commands, UINT frameIndex, GpuPass pass) const;
    void EndGpuPass(ID3D12GraphicsCommandList* commands, UINT frameIndex, GpuPass pass) const;

    class ScenePass {
    public:
        virtual ~ScenePass() = default;
        virtual void ReloadShaders(const DxContext& context, std::ostream& log) = 0;
        virtual void Resize(const DxContext&) {}
        virtual void RecordCompute(const DxContext&, ID3D12GraphicsCommandList*, UINT, const FrameConstants&) {}
        virtual void FlushStreamingUploadsDirect(ID3D12GraphicsCommandList*, UINT) {}
        virtual void RecordRvt(const DxContext&, ID3D12GraphicsCommandList*, UINT, const FrameConstants&, bool) {}
        virtual bool WarmRvtBake() const { return false; }
        virtual UINT ResidentPages() const { return 0; }
        virtual void ReportStreaming(std::ostream&) const {}
        virtual bool HasStreamingUploads() const { return false; }
        virtual void FlushStreamingUploadsAsync(ID3D12GraphicsCommandList*, ID3D12GraphicsCommandList*,
                                                BarrierBatcher&, UINT) {}
        virtual void TransferComputeTextures(BarrierBatcher&, D3D12_RESOURCE_STATES, D3D12_RESOURCE_STATES) {}
        virtual void RecordAsyncCompute(const DxContext&, ID3D12GraphicsCommandList*, UINT, const FrameConstants&) {}
        virtual void RecordZPrepass(const DxContext&, ID3D12GraphicsCommandList*, UINT) {}
        virtual void RecoverOccludedProps(const DxContext&, ID3D12GraphicsCommandList*, UINT) {}
        virtual void DrawRecoveredDepth(const DxContext&, ID3D12GraphicsCommandList*) {}
        virtual ID3D12Resource* RecoveryPredicate() const { return nullptr; }
        // HDR color and read-only depth are bound for depth-equal shading.
        virtual void Record(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) = 0;
        virtual void RecordBirds(const DxContext&, ID3D12GraphicsCommandList*, UINT) {}
        virtual void RecordWater(const DxContext&, ID3D12GraphicsCommandList*, UINT) {}
        virtual void RecordWaterPrepass(const DxContext&, ID3D12GraphicsCommandList*, UINT) {}
        // Drawn after Early-Z sky pass (ocean blending, translucent ribbons, lantern halo, particles).
        virtual void RecordAfterSky(const DxContext&, ID3D12GraphicsCommandList*, UINT) {}
    };

    [[nodiscard]] DXGI_FORMAT SceneColorFormat() const { return sceneColorFormat_; }
    static constexpr DXGI_FORMAT VelocityFormat = DXGI_FORMAT_R16G16_FLOAT;
    static constexpr RenderSlot RtWitchIndexSlot = SRV_RtWitchIndices;
    static constexpr DXGI_FORMAT NormalFormat = DXGI_FORMAT_R10G10B10A2_UNORM;
    static constexpr DXGI_FORMAT SceneDepthFormat = DXGI_FORMAT_D32_FLOAT;
    enum RootParameter : UINT { FrameCB, SceneViews, PassConstants, Samplers, PassConstantCount = 8 };
    DxContext(HWND window, UINT width, UINT height, bool debugLayer,
              const std::filesystem::path& executableDirectory, std::ostream& log,
              std::unique_ptr<ScenePass> scene = {}, bool gpuTiming = false, bool allowDxr = true,
              bool allowTaa = true, bool vsync = true, HdrMode hdrMode = HdrMode::Auto,
              UpscalerMode mode = UpscalerMode::Taau, UpscaleQuality quality = UpscaleQuality::NativeAA,
              ReflexMode reflex = ReflexMode::On, bool requestFg = false, bool automatedCapture = false, bool asyncQueues = true);
    ~DxContext();
    DxContext(const DxContext&) = delete;
    DxContext& operator=(const DxContext&) = delete;

    // Returns false if PNG export fails after the frame has been presented.
    bool Render(const FrameConstants& constants, const std::filesystem::path& capture = {},
                const UiOverlayFrame& overlay = {}, bool preparingCapture = false);
    void BeginFrame();
    void EndSimulation();
    void SetReflexMode(ReflexMode mode);
    bool ReflexAvailable() const { return capabilities_.reflexSupported; }
    std::string ReflexLatencySummary() const;
    const RenderCapabilities& Capabilities() const { return capabilities_; }
    void SetVsync(bool enabled);
    void SetUpscalerConfig(UpscalerMode mode, UpscaleQuality quality);
    void SetVrsEnabled(bool enabled) { vrsEnabled_ = enabled; }
    void SetMotionBlurStrength(float strength);
    void SetDebugMv(bool enabled) { debugMv_ = enabled; }
    void SetVrsActive(ID3D12GraphicsCommandList* commands, bool enable) const;
    bool VrsTier2Supported() const { return vrsTier2Supported_; }
    UpscalerMode ActiveUpscaler() const { return activeUpscaler_; }
    UINT RenderWidth() const { return renderWidth_; }
    UINT RenderHeight() const { return renderHeight_; }
    UINT RenderAllocWidth() const { return renderAllocWidth_; }
    UINT RenderAllocHeight() const { return renderAllocHeight_; }
    UINT ActiveRenderWidth() const { return renderWidth_; }
    UINT ActiveRenderHeight() const { return renderHeight_; }
    bool HdrActive() const { return hdrActive_; }
    UINT64 UiUploads() const { return uiUploads_; }
    UINT64 UiComposites() const { return uiComposites_; }
    void Resize(UINT width, UINT height);
    bool ReloadShaders();
    [[nodiscard]] bool HasShaders() const noexcept { return sky_ != nullptr; }
    void WaitForGpu() const;
    void SubmitImmediate(ID3D12GraphicsCommandList* list) const;
    [[nodiscard]] bool OmmTraversalEnabled() const noexcept { return ommTraversalEnabled_; }
    [[nodiscard]] bool OmmSupported() const noexcept { return ommSupported_; }
    [[nodiscard]] bool DxrEnabled() const { return dxrEnabled_; }
    [[nodiscard]] bool TaaEnabled() const { return activeUpscaler_ != UpscalerMode::Off; }
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE SceneRtv() const;
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE VelocityRtv() const;
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE ReactiveRtv() const;
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE WitchMaskRtv() const;
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE CityRoughnessRtv() const;
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE NormalRtv() const;
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE SceneDsv() const;
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE SceneReadOnlyDsv() const;
    [[nodiscard]] ID3D12Device* Device() const { return device_.Get(); }
    [[nodiscard]] ID3D12CommandQueue* Queue() const { return queue_.Get(); }
    [[nodiscard]] ID3D12GraphicsCommandList4* RaytracingCommands() const { return commands4_.Get(); }
    [[nodiscard]] ID3D12CommandSignature* DrawIndirectSignature() const { return drawIndirect_.Get(); }
    [[nodiscard]] ID3D12RootSignature* RootSignature() const { return root_.Get(); }
    [[nodiscard]] ID3D12RootSignature* ComputeRootSignature() const { return computeRoot_.Get(); }
    [[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE SamplerTable() const { return samplerHeap_->GetGPUDescriptorHandleForHeapStart(); }
    [[nodiscard]] const ShaderCompiler& Shaders() const { return shaders_; }
    [[nodiscard]] UINT Width() const { return displayWidth_; }
    [[nodiscard]] UINT Height() const { return displayHeight_; }
    [[nodiscard]] static constexpr UINT FrameCount() { return BufferCount; }
    [[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS ConstantsAddress(UINT frameIndex) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> CreateDefaultBuffer(
        UINT64 bytes, D3D12_RESOURCE_STATES state, D3D12_RESOURCE_FLAGS flags) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> CreateComputeTexture(
        UINT width, UINT height, RenderSlot srv, RenderSlot uav, const wchar_t* name,
        DXGI_FORMAT format = DXGI_FORMAT_R16G16B16A16_FLOAT, ID3D12DescriptorHeap* heap = nullptr,
        D3D12_RESOURCE_STATES initial = D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> CreateComputeTexture2DArray(
        UINT w, UINT h, UINT slices, RenderSlot srv, RenderSlot uav, const wchar_t* name, DXGI_FORMAT format,
        D3D12_RESOURCE_STATES initial) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> CreateComputeTexture3D(
        UINT w, UINT h, UINT d, RenderSlot srv, RenderSlot uav, const wchar_t* name, DXGI_FORMAT format) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12PipelineState> CreateComputePipeline(
        const wchar_t* file, const wchar_t* entry, std::ostream& log) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12PipelineState> CreateGraphicsPipeline(
        std::wstring_view key, D3D12_GRAPHICS_PIPELINE_STATE_DESC desc,
        const ShaderCompiler::Bytecode& vs, const ShaderCompiler::Bytecode& ps) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> CreateUploadBuffer(UINT64 bytes) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> UploadToDefaultBuffer(
        std::span<const std::byte> data, D3D12_RESOURCE_STATES state,
        D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> CreateTexture2D(
        UINT width, UINT height, DXGI_FORMAT format, RenderSlot srvSlot,
        D3D12_RESOURCE_STATES initialState, const wchar_t* name) const;
    Microsoft::WRL::ComPtr<ID3D12Resource> UploadTexture2DDds(DdsImage image, RenderSlot slot, const wchar_t* name) const;
    Microsoft::WRL::ComPtr<ID3D12Resource> UploadTexture2DArrayDds(std::span<DdsImage> images, RenderSlot slot, const wchar_t* name) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> UploadTexture2D(
        UINT width, UINT height, DXGI_FORMAT format, UINT bytesPerPixel,
        std::span<const std::byte> data, RenderSlot srvSlot, const wchar_t* name) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> UploadTexture3D(
        UINT size, DXGI_FORMAT format, UINT bytesPerPixel, std::span<const std::byte> data,
        RenderSlot srvSlot, const wchar_t* name) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> UploadTexture2DMips(
        UINT width, UINT height, DXGI_FORMAT format,
        const std::vector<std::vector<uint8_t>>& mips, RenderSlot srvSlot, const wchar_t* name) const;
    [[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Resource> UploadTexture2DArray(
        UINT width, UINT height, UINT layers, DXGI_FORMAT format,
        const std::vector<std::vector<std::vector<uint8_t>>>& layerMips,
        RenderSlot srvSlot, const wchar_t* name) const;
    struct GpuTiming : FrameTiming {
        std::array<double, GpuPassCount> passTotalMs{};
        std::array<UINT64, GpuPassCount> passFrames{};
        FrameTiming steadyDdgi{};
        [[nodiscard]] double PassAverageMs(UINT p) const {
            return passFrames[p] ? passTotalMs[p] / static_cast<double>(passFrames[p]) : 0.0;
        }
    };
    GpuTiming TakeGpuTiming(std::vector<double>* allFrameSamplesMs = nullptr);
    [[nodiscard]] ID3D12Device5* RaytracingDevice() const { return dxrEnabled_ ? device5_.Get() : nullptr; }
    [[nodiscard]] ID3D12DescriptorHeap* ResourceHeap() const { return resourceHeap_.Get(); }
    [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE CpuSlot(RenderSlot slot) const;
    [[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE GpuSlot(RenderSlot slot) const;
    UINT64 ReportValidation() const;

private:
    static constexpr UINT BufferCount = 3;
    static constexpr UINT QueriesPerFrame = 2 * GpuPassCount;
    static_assert(GpuPassCount <= 64);
    void SelectDevice(bool allowDxr);
    D3D12_CPU_DESCRIPTOR_HANDLE HeapSlot(ID3D12DescriptorHeap* heap, RenderSlot slot) const;
    void DetectHdr(HWND window, HdrMode mode);
    Microsoft::WRL::ComPtr<ID3D12Resource> UploadTextureVolume(UINT width, UINT height, UINT depth, bool volume, DXGI_FORMAT format,
        UINT bytesPerPixel, std::span<const std::byte> data, RenderSlot srvSlot, const wchar_t* name,
        D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE) const;
    void CreateTargets();
    void CreateRenderTargets();
    void BuildHiZ(UINT frameIndex, UINT w, UINT h, UINT mips);
    void UpdateResolution();
    void ConfigureUpscaler();
    void CreateTimingResources();
    void CreateRootSignature();
    void DispatchRenderReducedRes(ID3D12PipelineState* pipeline, ID3D12Resource* output, UINT divisor);
    void DispatchDisplayReducedRes(ID3D12PipelineState* pipeline, ID3D12Resource* output, UINT divisor);
    void DispatchTexture(ID3D12PipelineState* pipeline, ID3D12Resource* output, UINT width, UINT height,
                         D3D12_RESOURCE_STATES idle = D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
    void CreateLightingResources();
    void CreateAtmosphereResources();
    void RecordAsyncCompute(ID3D12GraphicsCommandList*, UINT, const FrameConstants&);
    void TransferComputeTextures(ID3D12GraphicsCommandList*, D3D12_RESOURCE_STATES, D3D12_RESOURCE_STATES,
                                const FrameConstants&, bool staticLuts);
    void RecordAtmosphere(UINT frameIndex, const FrameConstants& constants);
    void DispatchGroups(ID3D12PipelineState* pipeline, ID3D12Resource* output, UINT x, UINT y, UINT z,
                        D3D12_RESOURCE_STATES idle = D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
    void RecordDdgi(UINT frameIndex, const DdgiUpdate& update);
    void RecordLightClusters(UINT frameIndex);
    void RecordRayLighting(UINT frameIndex, UINT cur, bool contact);
    void RecordGodRays(UINT frameIndex, const FrameConstants& constants);
    UINT RecordPostEffects(UINT frameIndex, UINT resolvedSceneSlot, const FrameConstants& constants);
    void UploadOverlay(UINT frameIndex, const UiOverlayFrame& overlay);
    void WaitForFence(UINT64 value) const;
    UINT64 Signal() const;
    void CollectTiming(UINT index);

    template<class T>
    using Ptr = Microsoft::WRL::ComPtr<T>;
    struct Frame {
        Ptr<ID3D12CommandAllocator> allocator;
        Ptr<ID3D12Resource> backbuffer;
        UINT64 fence = 0;
        bool warmRvtBake{}, captureRvtBake{};
        bool timestampPending = false, ddgiSteady = false;
    };
    std::ostream& log_;
    ShaderCompiler shaders_;
    RenderCapabilities capabilities_{};
    std::unique_ptr<StreamlineBackend> streamline_;
    std::unique_ptr<Fsr3Upscaler> fsr_;
    Ptr<IDXGIFactory6> factory_;
    Ptr<ID3D12Device> device_;
    mutable PsoCache psoCache_;
    Ptr<ID3D12Device5> device5_;
    Ptr<ID3D12InfoQueue> infoQueue_;
    Ptr<ID3D12CommandQueue> queue_;
    AsyncQueue copyQueue_, computeQueue_;
    bool asyncQueuesEnabled_ = true;
    mutable std::array<uint64_t,BufferCount> computePassMask_{};
    static_assert(BufferCount==AsyncQueue::Frames);
    Ptr<IDXGISwapChain3> swapchain_;
    Microsoft::WRL::Wrappers::Event frameLatencyWaitable_;
    Ptr<ID3D12GraphicsCommandList> commands_, graphicsPrepass_, graphicsShading_, graphicsRelease_, graphicsAcquire_;
    Ptr<ID3D12Fence> graphicsReadyFence_;
    UINT64 graphicsReadyValue_{};
    Ptr<ID3D12GraphicsCommandList4> commands4_;
    Ptr<ID3D12GraphicsCommandList5> commands5_, prepassVrs_, shadingVrs_;
    Ptr<ID3D12CommandSignature> drawIndirect_;
    Ptr<ID3D12Resource> hizTex_;
    Ptr<ID3D12PipelineState> hizFirst_, hizReduce_;
    bool hizValid_ = false;
    Ptr<ID3D12DescriptorHeap> resourceHeap_, samplerHeap_, rtvHeap_, dsvHeap_;
    Ptr<ID3D12Resource> sceneColor_, sceneDepth_, preWaterColor_, preWaterDepth_, sceneNormal_, velocity_, constants_;
    Ptr<ID3D12Resource> reactiveMask_, witchMask_, cityRoughness_, upscaledColor_, motionBlurTileMax_, motionBlurNeighborMax_, motionBlurOut_, vrsImage_;
    Ptr<ID3D12RootSignature> root_, computeRoot_;
    std::uint64_t graphicsRootHash_ = 0, computeRootHash_ = 0;
    Ptr<ID3D12QueryHeap> timestampHeap_;
    Ptr<ID3D12Resource> timestamps_;
    Ptr<ID3D12Resource> godRaysRaw_, godRays_;
    std::array<Ptr<ID3D12Resource>, 6> bloomDown_;
    std::array<Ptr<ID3D12Resource>, 5> bloomUp_;
    std::array<Ptr<ID3D12Resource>, 3> gradingLuts_;
    Ptr<ID3D12Resource> luminanceHistogram_, exposureTex_, lensFlare_, dofCoc_, dofColorA_, dofColorB_;
    struct AtmospherePipelines {
        Ptr<ID3D12PipelineState> transmittance, multiScatter, skyView, aerial, shape, detail, shadow, inject, integrate, composite;
    } atmosphere_;
    Ptr<ID3D12Resource> atmosTrans_, atmosMulti_, atmosSky_, atmosAerial_, cloudShape_, cloudDetail_, cloudShadow_, fogIntegrated_;
    std::array<Ptr<ID3D12Resource>, 2> fogScatter_, cloudDepth_;
    bool atmosphereBakePending_ = true, fogHistoryValid_ = false;
    Ptr<ID3D12Resource> cloudMacro_, noiseLut_;
    std::array<Ptr<ID3D12Resource>, 2> cloudHistory_, godRaysHistory_;
    std::array<Ptr<ID3D12Resource>, 2> taaHistory_;
    DdgiSchedule ddgiSchedule_;
    Ptr<ID3D12Resource> ddgiRays_, clusterGrid_, clusterIndices_;
    std::array<Ptr<ID3D12Resource>, 3> ddgiIrradiance_, ddgiDistance_;
    // During three-cascade updates preserve the first two ray batches until all
    // traces finish reading last frame's atlases.
    std::array<Ptr<ID3D12Resource>, 2> ddgiSavedRays_;
    Ptr<ID3D12PipelineState> ddgiTrace_, ddgiIrrBlend_, ddgiDistBlend_, ddgiBorder_, lightCluster_;
    Ptr<ID3D12Resource> rtLightRaw_, rtLightFiltered_;
    std::array<Ptr<ID3D12Resource>, 2> rtLightHistory_;
    std::array<Ptr<ID3D12Resource>, 2> rtMoments_, waterReflHistory_;
    Ptr<ID3D12Resource> rtAtrousPing_, contactShadow_;
    Ptr<ID3D12Resource> waterReflRaw_, waterReflMeta_, waterReflPrevMeta_, waterReflFiltered_;
    Ptr<ID3D12Resource> cityReflRaw_, cityReflMeta_, cityReflPrevMeta_, cityReflFiltered_;
    std::array<Ptr<ID3D12Resource>, 2> cityReflHistory_;
    Ptr<ID3D12Resource> restirRaw_, restirFiltered_;
    std::array<Ptr<ID3D12Resource>, 2> restirHistory_, restirRes_;
    Ptr<ID3D12PipelineState> contactCs_, waterTemporal_, waterFilter_;
    Ptr<ID3D12PipelineState> rtTrace_, rtTemporal_, rtFilter_, waterReflCs_;
    Ptr<ID3D12PipelineState> cityReflTrace_, cityReflTemporal_, cityReflFilter_;
    Ptr<ID3D12PipelineState> restirInitial_, restirSpatial_;
    Ptr<ID3D12PipelineState> cloudsCs_, godRaysMarch_, godRaysFilterH_, godRaysFilterV_, motionVectorFill_, vrsRate_;
    std::unique_ptr<Upscaler> upscaler_;
    struct OpticalPipelines {
        Ptr<ID3D12PipelineState> prefilter, downsample, upsample, clearHistogram, histogram, adapt;
        Ptr<ID3D12PipelineState> flare, coc, gather, tent, tileMax, neighborMax, blurGather;
    } optical_;
    Ptr<ID3D12PipelineState> sky_, post_, postWithUi_, postHud_;
    Ptr<ID3D12Resource> hudlessColor_;
    Ptr<ID3D12Resource> uiOverlay_;
    std::array<Ptr<ID3D12Resource>, BufferCount> uiStaging_;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT uiFootprint_{};
    UINT64 uiUploads_ = 0, uiComposites_ = 0;
    Ptr<ID3D12Fence> fence_;
    Microsoft::WRL::Wrappers::Event fenceEvent_;
    std::array<Frame, BufferCount> frames_;
    std::byte* mappedConstants_ = nullptr;
    bool hdrDisplaySupported_ = false, hdrActive_ = false;
    float hdrMaxNits_ = 800.0f;
    DXGI_FORMAT backbufferFormat_ = DXGI_FORMAT_R8G8B8A8_UNORM;
    DXGI_FORMAT sceneColorFormat_ = DXGI_FORMAT_R16G16B16A16_FLOAT;
    UINT displayWidth_, displayHeight_, resourceStride_ = 0, rtvStride_ = 0, dsvStride_ = 0;
    UINT swapChainFlags_ = 0;
    mutable UINT64 nextFence_ = 0;
    UINT64 timestampFrequency_ = 0;
    UINT64 graphicsEpoch_{}, computeEpoch_{};
    double computeEpochOffsetMs_{}, prepassOverlapMs_{};
    UINT64 overlapFrames_{}, measuredAsyncFrames_{};
    double flightBakeMs_{}, maxFlightBakeMs_{}, warmBakeMs_{}, captureBakeMs_{}, maxCaptureBakeMs_{};
    UINT64 flightBakeFrames_{}, warmBakeFrames_{}, captureBakeFrames_{}, overBudgetBakeFrames_{};
    mutable std::array<std::uint64_t, BufferCount> framePassMask_{};
    std::array<double, GpuPassCount> passMilliseconds_{};
    std::array<UINT64, GpuPassCount> passCounts_{};
    std::vector<double> frameSamplesMs_;
    FrameTiming steadyDdgi_{};
    bool vsync_ = true, allowTearing_ = false;
    D3D12_RAYTRACING_TIER raytracingTier_ = D3D12_RAYTRACING_TIER_NOT_SUPPORTED;
    bool ommTraversalEnabled_ = false;
    bool ommSupported_ = false;
    bool dxrEnabled_ = false;
    std::optional<UpscalerMode> pendingFallback_;
    bool fgResizeFrame_ = false;
    UpscalerMode activeUpscaler_ = UpscalerMode::Taau;
    UpscaleQuality upscaleQuality_ = UpscaleQuality::NativeAA;
    UINT renderWidth_ = 0, renderHeight_ = 0, renderAllocWidth_ = 0, renderAllocHeight_ = 0;
    bool vrsTier2Supported_ = false, vrsEnabled_ = false, debugMv_ = false, profileGpu_ = false;
    UINT vrsTileSize_ = 16;
    float motionBlurStrength_ = 0, dynamicScale_ = 1, emaGpuMs_ = 0;
    float prevWindSpin_ = 0, prevWindEnergy_ = 0, prevTime_ = 0;
    XMFLOAT2 prevJitter_{};
    bool hasHistory_ = false;
    bool godRaysActiveLastFrame_ = false;
    RenderSlot previousResolvedSlot_ = SRV_SceneColor;
    UINT frameCounter_ = 0;
    XMFLOAT4X4 prevViewProjNoJitter_{};
    XMFLOAT3 prevCameraPos_{};
    XMFLOAT3 prevWitchPos_{};
    std::unique_ptr<ScenePass> scene_;
};
}
