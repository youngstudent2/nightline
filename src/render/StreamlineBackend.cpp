#include "StreamlineBackend.h"
#ifdef WW_HAS_STREAMLINE
#include <sl_helpers.h>
#include <sl_matrix_helpers.h>
#include <sl_security.h>
#include <wrl/client.h>
#include <bit>
#include <mutex>
#include <vector>

namespace ww {
namespace {
using Microsoft::WRL::ComPtr;
constexpr auto Ok = sl::Result::eOk;
constexpr auto UntilPresent = sl::ResourceLifecycle::eValidUntilPresent;
constexpr auto UntilEvaluate = sl::ResourceLifecycle::eValidUntilEvaluate;
constexpr auto Tex = sl::ResourceType::eTex2d;

// SDK workers can report asynchronously. Only the rendering thread writes to engine.log.
std::mutex messageMutex;
std::vector<std::string> messages;
void LogMessage(sl::LogType type, const char* msg) {
    std::string_view line(msg);
    if (type == sl::LogType::eInfo && line.find("requirements -") == line.npos &&
        line.find("snippet:") == line.npos && line.find("app id is") == line.npos &&
        line.find("Upgrading") == line.npos && line.find("Shutting down NGX") == line.npos) return;
    std::lock_guard lock(messageMutex);
    messages.emplace_back(msg);
}
void FlushMessages(std::ostream& log) {
    std::vector<std::string> pending;
    { std::lock_guard lock(messageMutex); messages.swap(pending); }
    for (const auto& msg : pending) log << "[Streamline] " << msg << (msg.ends_with('\n') ? "" : "\n");
}
void Check(sl::Result result, const char* operation) {
    if (result != Ok) throw std::runtime_error(std::format("{}: {}", operation, sl::getResultAsStr(result)));
}

class StreamlineUpscaler final : public StreamlineBackend {
    PFun_slInit* slInit{};
    PFun_slShutdown* slShutdown{};
    PFun_slIsFeatureSupported* slIsFeatureSupported{};
    PFun_slGetFeatureRequirements* slGetFeatureRequirements{};
    PFun_slSetD3DDevice* slSetD3DDevice{};
    PFun_slUpgradeInterface* slUpgradeInterface{};
    PFun_slGetNativeInterface* slGetNativeInterface{};
    PFun_slGetNewFrameToken* slGetNewFrameToken{};
    PFun_slSetConstants* slSetConstants{};
    PFun_slSetTagForFrame* slSetTagForFrame{};
    PFun_slEvaluateFeature* slEvaluateFeature{};
    PFun_slFreeResources* slFreeResources{};
    PFun_slSetFeatureLoaded* slSetFeatureLoaded{};
    PFun_slGetFeatureFunction* slGetFeatureFunction{};
    PFun_slDLSSGetOptimalSettings* slDLSSGetOptimalSettings{};
    PFun_slDLSSSetOptions* slDLSSSetOptions{};
    PFun_slDLSSGetState* slDLSSGetState{};
    PFun_slReflexSetOptions* slReflexSetOptions{};
    PFun_slReflexSleep* slReflexSleep{};
    PFun_slReflexGetState* slReflexGetState{};
    PFun_slPCLSetMarker* slPCLSetMarker{};
    PFun_slDLSSGSetOptions* slDLSSGSetOptions{};
    PFun_slDLSSGGetState* slDLSSGGetState{};
    HMODULE module_{};
    bool initialized_{}, evaluated_{}, fgHooked_{}, fgInUse_{}, simulationEnded_{};
    uint32_t fgMax_{}, presents_{}, frameId_{}, fgWidth_{}, fgHeight_{};
    bool fgDynamic_{};
    sl::DLSSGState fgState_{};
    uint64_t actualPresents_{};
    std::ostream& log_;
    sl::FrameToken* token_{};
    const sl::ViewportHandle viewport_{0};
    sl::float4x4 lastCamera_{}, lastProj_{};
    sl::DLSSOptimalSettings optimal_{};
    ComPtr<ID3D12Device> proxyDevice_;
    ComPtr<IDXGIFactory6> proxyFactory_;
    ComPtr<ID3D12CommandQueue> presentingQueue_;

    template<class F> bool Import(F*& out, sl::Feature feature, const char* name) {
        void* address{};
        if (slGetFeatureFunction(feature, name, address) != Ok) return false;
        out = reinterpret_cast<F*>(address);
        return out != nullptr;
    }
    template<class T> ComPtr<T> Upgrade(T* native) {
        void* upgraded = native;
        Check(slUpgradeInterface(&upgraded), "slUpgradeInterface");
        if (upgraded == native) return ComPtr<T>(native);
        ComPtr<T> owner;
        owner.Attach(static_cast<T*>(upgraded)); // The proxy constructor owns a new native reference.
        return owner;
    }
    void Marker(sl::PCLMarker marker) {
        if (slPCLSetMarker && token_) Check(slPCLSetMarker(marker, *token_), "slPCLSetMarker");
    }
    void FgStats() const {
        const auto& s = fgState_;
        log_ << std::format("[Streamline] DLSS-G status={} numFramesToGenerateMax={} numFramesActuallyPresented={} cumulative={} rendered={}\n",
            uint32_t(s.status), s.numFramesToGenerateMax, s.numFramesActuallyPresented, actualPresents_, presents_);
    }
public:
    explicit StreamlineUpscaler(std::ostream& log) : log_(log) {}
    ~StreamlineUpscaler() override {
        Shutdown();
        presentingQueue_.Reset();
        proxyFactory_.Reset();
        proxyDevice_.Reset();
        if (module_) FreeLibrary(module_);
        FlushMessages(log_);
    }
    bool Load(const std::filesystem::path& dir) {
        const auto path = std::filesystem::absolute(dir / L"sl.interposer.dll");
        if (!std::filesystem::exists(path) || !sl::security::verifyEmbeddedSignature(path.c_str())) return false;
        module_ = LoadLibraryW(path.c_str());
        if (!module_) return false;
        const auto load = [this](auto& fn, const char* name) {
            fn = std::bit_cast<std::remove_reference_t<decltype(fn)>>(GetProcAddress(module_, name));
            return fn != nullptr;
        };
        if (!(load(slInit, "slInit") &&
              load(slShutdown, "slShutdown") &&
              load(slIsFeatureSupported, "slIsFeatureSupported") &&
              load(slGetFeatureRequirements, "slGetFeatureRequirements") &&
              load(slSetD3DDevice, "slSetD3DDevice") &&
              load(slUpgradeInterface, "slUpgradeInterface") &&
              load(slGetNativeInterface, "slGetNativeInterface") &&
              load(slGetNewFrameToken, "slGetNewFrameToken") &&
              load(slSetConstants, "slSetConstants") &&
              load(slSetTagForFrame, "slSetTagForFrame") &&
              load(slEvaluateFeature, "slEvaluateFeature") &&
              load(slFreeResources, "slFreeResources") &&
              load(slSetFeatureLoaded, "slSetFeatureLoaded") &&
              load(slGetFeatureFunction, "slGetFeatureFunction"))) return false;
        const sl::Feature features[]{sl::kFeatureDLSS, sl::kFeatureReflex, sl::kFeaturePCL, sl::kFeatureDLSS_G};
        const wchar_t* paths[]{dir.c_str()};
        sl::Preferences p{};
        p.showConsole = false;
        p.logLevel = sl::LogLevel::eDefault;
        p.logMessageCallback = LogMessage;
        p.pathsToPlugins = paths;
        p.numPathsToPlugins = 1;
        p.flags = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseManualHooking |
                  sl::PreferenceFlags::eUseFrameBasedResourceTagging;
        p.renderAPI = sl::RenderAPI::eD3D12;
        p.engine = sl::EngineType::eCustom;
        p.engineVersion = "1.0.0";
        p.projectId = "7d4a58c2-91b3-4f10-8a5e-2c91b4e7d031";
        p.featuresToLoad = features;
        p.numFeaturesToLoad = UINT(std::size(features));
        const auto result = slInit(p, sl::kSDKVersion);
        initialized_ = result == Ok;
        log_ << "[Streamline] slInit " << sl::getResultAsStr(result) << '\n';
        FlushMessages(log_);
        return initialized_;
    }
    bool Bind(ID3D12Device* device, bool requestFg, RenderCapabilities& caps) override {
        auto luid = device->GetAdapterLuid();
        sl::AdapterInfo info{};
        info.deviceLUID = reinterpret_cast<uint8_t*>(&luid);
        info.deviceLUIDSizeInBytes = sizeof(luid);
        const auto probe = [&](sl::Feature f) { return slIsFeatureSupported(f, info); };
        const sl::Feature features[]{sl::kFeatureDLSS, sl::kFeatureDLSS_G, sl::kFeatureReflex, sl::kFeaturePCL};
        for (const auto feature : features)
            log_ << "[Streamline] Adapter probe " << sl::getFeatureAsStr(feature) << ' ' << sl::getResultAsStr(probe(feature)) << '\n';
        if (slSetD3DDevice(device) != Ok) return false;
        caps.dlssSupported = probe(sl::kFeatureDLSS) == Ok &&
            Import(slDLSSGetOptimalSettings, sl::kFeatureDLSS, "slDLSSGetOptimalSettings") &&
            Import(slDLSSSetOptions, sl::kFeatureDLSS, "slDLSSSetOptions") &&
            Import(slDLSSGetState, sl::kFeatureDLSS, "slDLSSGetState");
        const auto fgResult = probe(sl::kFeatureDLSS_G);
        caps.dlssFgSupported = fgResult == Ok;
        sl::FeatureRequirements requirements{};
        if ((fgResult == Ok || fgResult == sl::Result::eErrorOSDisabledHWS) &&
            slGetFeatureRequirements(sl::kFeatureDLSS_G, requirements) == Ok &&
            (requirements.flags & sl::FeatureRequirementFlags::eHardwareSchedulingRequired)) {
            if (fgResult == Ok) log_ << "[Streamline] Windows HWS required and enabled (adapter support check passed)\n";
            if (fgResult == sl::Result::eErrorOSDisabledHWS) log_ << "[Streamline] Windows HWS disabled\n";
        }
        const bool pcl = probe(sl::kFeaturePCL) == Ok && Import(slPCLSetMarker, sl::kFeaturePCL, "slPCLSetMarker");
        sl::ReflexState state{};
        caps.reflexSupported = probe(sl::kFeatureReflex) == Ok && pcl &&
            Import(slReflexSetOptions, sl::kFeatureReflex, "slReflexSetOptions") &&
            Import(slReflexSleep, sl::kFeatureReflex, "slReflexSleep") &&
            Import(slReflexGetState, sl::kFeatureReflex, "slReflexGetState") &&
            slReflexGetState(state) == Ok && state.lowLatencyAvailable;
        if (!caps.reflexSupported) { slReflexSetOptions = nullptr; slReflexSleep = nullptr; }
        if (caps.dlssFgSupported && requestFg && caps.reflexSupported &&
            Import(slDLSSGSetOptions, sl::kFeatureDLSS_G, "slDLSSGSetOptions") &&
            Import(slDLSSGGetState, sl::kFeatureDLSS_G, "slDLSSGGetState")) {
            sl::DLSSGState fg{};
            if (slDLSSGGetState(viewport_, fg, nullptr) == Ok) fgMax_ = fg.numFramesToGenerateMax;
        }
        fgHooked_ = caps.dlssFgActive = fgMax_ > 0;
        if (!fgHooked_ && caps.dlssFgSupported) Check(slSetFeatureLoaded(sl::kFeatureDLSS_G, false), "Disable FG hook");
        log_ << std::format("[Streamline] DLSS supported={} DLSS-G={} hooked={} Reflex lowLatencyAvailable={} PCL={}\n",
                            caps.dlssSupported, sl::getResultAsStr(fgResult), fgHooked_, caps.reflexSupported, pcl);
        return caps.dlssSupported || pcl || caps.reflexSupported;
    }
    void CreateQueue(ID3D12Device* device, IDXGIFactory6* factory, const D3D12_COMMAND_QUEUE_DESC& desc,
                     ID3D12CommandQueue** nativeQueue) override {
        proxyFactory_ = Upgrade(factory);
        proxyDevice_ = Upgrade(device);
        CheckHr(proxyDevice_->CreateCommandQueue(&desc, IID_PPV_ARGS(&presentingQueue_)), "Streamline graphics queue");
        void* native{};
        Check(slGetNativeInterface(presentingQueue_.Get(), &native), "slGetNativeInterface(queue)");
        *nativeQueue = static_cast<ID3D12CommandQueue*>(native); // slGetNativeInterface adds a reference.
    }
    HRESULT CreateSwapchain(HWND window, const DXGI_SWAP_CHAIN_DESC1& desc, IDXGISwapChain1** chain) override {
        return proxyFactory_->CreateSwapChainForHwnd(presentingQueue_.Get(), window, &desc, nullptr, nullptr, chain);
    }
    void SetReflex(ReflexMode mode) override {
        if (!slReflexSetOptions) return;
        sl::ReflexOptions options{};
        options.mode = static_cast<sl::ReflexMode>(EffectiveReflex(mode, fgHooked_));
        Check(slReflexSetOptions(options), "slReflexSetOptions");
        log_ << "[Streamline] Reflex mode=" << int(options.mode) << '\n';
    }
    std::string LatencySummary() override {
        sl::ReflexState state{};
        if (!slReflexGetState || slReflexGetState(state) != Ok || !state.latencyReportAvailable)
            return "Reflex latency report unavailable";
        double render = 0, pc = 0;
        unsigned n = 0;
        for (const auto& r : state.frameReport) {
            if (!r.simStartTime || !r.renderSubmitStartTime || r.gpuRenderEndTime <= r.renderSubmitStartTime ||
                r.gpuRenderEndTime <= r.simStartTime) continue;
            render += double(r.gpuRenderEndTime - r.renderSubmitStartTime);
            pc += double(r.gpuRenderEndTime - r.simStartTime);
            ++n;
        }
        return n ? std::format("Reflex render latency {:.3f} ms, PC (simulation to GPU end) {:.3f} ms, {} reports",
                               render / (1000*n), pc / (1000*n), n) : "Reflex latency awaiting completed reports";
    }
    void BeginFrame() override {
        FlushMessages(log_);
        ++frameId_;
        Check(slGetNewFrameToken(token_, &frameId_), "slGetNewFrameToken");
        if (slReflexSleep) Check(slReflexSleep(*token_), "slReflexSleep");
        Marker(sl::PCLMarker::eSimulationStart);
        simulationEnded_ = false;
    }
    void EndSimulation() override {
        Marker(sl::PCLMarker::eSimulationEnd);
        simulationEnded_ = true;
    }
    void BeginSubmit() override {
        if (!token_) BeginFrame();
        if (!simulationEnded_) EndSimulation();
        Marker(sl::PCLMarker::eRenderSubmitStart);
    }
    void BeginPresent() override {
        Marker(sl::PCLMarker::eRenderSubmitEnd);
        Marker(sl::PCLMarker::ePresentStart);
    }
    void EndPresent() override {
        Marker(sl::PCLMarker::ePresentEnd);
        token_ = nullptr;
        if (fgHooked_) {
            ++presents_;
            Check(slDLSSGGetState(viewport_, fgState_, nullptr), "slDLSSGGetState");
            actualPresents_ += fgState_.numFramesActuallyPresented;
            if (presents_ % 30 == 0) FgStats();
        }
    }
    void Constants(const FrameConstants& c) override {
        sl::Constants s{};
        s.clipToLensClip = {sl::float4(1,0,0,0), sl::float4(0,1,0,0), sl::float4(0,0,1,0), sl::float4(0,0,0,1)};
        s.cameraViewToClip = std::bit_cast<sl::float4x4>(c.proj);
        sl::matrixFullInvert(s.clipToCameraView, s.cameraViewToClip);
        const sl::float4x4 camera{sl::float4(c.cameraRight.x,c.cameraRight.y,c.cameraRight.z,0),
                                  sl::float4(c.cameraUp.x,c.cameraUp.y,c.cameraUp.z,0),
                                  sl::float4(c.cameraForward.x,c.cameraForward.y,c.cameraForward.z,0),
                                  sl::float4(c.cameraPos.x,c.cameraPos.y,c.cameraPos.z,1)};
        s.reset = c.taaParams.z < 0.5f ? sl::eTrue : sl::eFalse;
        sl::float4x4 relative{}, clipToOldView{};
        sl::calcCameraToPrevCamera(relative, camera, s.reset ? camera : lastCamera_);
        sl::matrixMul(clipToOldView, s.clipToCameraView, relative);
        sl::matrixMul(s.clipToPrevClip, clipToOldView, s.reset ? s.cameraViewToClip : lastProj_);
        sl::matrixFullInvert(s.prevClipToClip, s.clipToPrevClip);
        lastCamera_ = camera;
        lastProj_ = s.cameraViewToClip;
        // NGX takes the projection displacement in top-left render pixels. The RTX 4070 Ti
        // stationary sign comparison resolves single roof edges with (+jx,+jy) on both axes.
        s.jitterOffset = {c.jitterParams.x, c.jitterParams.y};
        s.mvecScale = {1, 1};
        s.cameraPinholeOffset = {0, 0};
        s.cameraNear = 0.35f;
        s.cameraFar = 32000;
        s.cameraFOV = c.fovY;
        s.cameraAspectRatio = c.aspect;
        s.cameraPos = std::bit_cast<sl::float3>(c.cameraPos);
        s.cameraUp = std::bit_cast<sl::float3>(c.cameraUp);
        s.cameraFwd = std::bit_cast<sl::float3>(c.cameraForward);
        s.cameraRight = std::bit_cast<sl::float3>(c.cameraRight);
        s.depthInverted = s.cameraMotionIncluded = sl::eTrue;
        s.motionVectors3D = s.motionVectorsDilated = s.motionVectorsJittered = sl::eFalse;
        Check(slSetConstants(s, *token_, viewport_), "slSetConstants");
    }
    bool ConfigureDlss(UpscaleQuality q, UINT w, UINT h) override {
        sl::DLSSOptions options{};
        constexpr sl::DLSSMode modes[]{sl::DLSSMode::eDLAA, sl::DLSSMode::eMaxQuality, sl::DLSSMode::eBalanced,
                                       sl::DLSSMode::eMaxPerformance, sl::DLSSMode::eBalanced};
        options.mode = modes[int(q)];
        options.outputWidth = w;
        options.outputHeight = h;
        options.dlaaPreset = options.qualityPreset = options.balancedPreset = sl::DLSSPreset::ePresetK;
        options.performancePreset = sl::DLSSPreset::ePresetM;
        options.ultraPerformancePreset = sl::DLSSPreset::ePresetL;
        options.useAutoExposure = options.colorBuffersHDR = sl::eTrue;
        if (slDLSSGetOptimalSettings(options, optimal_) != Ok || !optimal_.optimalRenderWidth ||
            slDLSSSetOptions(viewport_, options) != Ok) return false;
        log_ << std::format("[Streamline] DLSS mode={} Preset {} optimal={}x{} range={}x{}..{}x{}\n",
            int(options.mode), q == UpscaleQuality::Performance ? 'M' : 'K', optimal_.optimalRenderWidth,
            optimal_.optimalRenderHeight, optimal_.renderWidthMin, optimal_.renderHeightMin,
            optimal_.renderWidthMax, optimal_.renderHeightMax);
        return true;
    }
    RenderResolution DlssSize(RenderResolution proposed, bool dynamic) const override {
        if (!dynamic) return {optimal_.optimalRenderWidth, optimal_.optimalRenderHeight};
        return {std::clamp(proposed.width, optimal_.renderWidthMin, optimal_.renderWidthMax),
                std::clamp(proposed.height, optimal_.renderHeightMin, optimal_.renderHeightMax)};
    }
    void FreeDlss() override {
        if (evaluated_) Check(slFreeResources(sl::kFeatureDLSS, viewport_), "slFreeResources(DLSS)");
        evaluated_ = false;
    }
    RenderSlot Record(const UpscaleFrame& f) override {
        constexpr auto read = D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;
        sl::Resource color(Tex,f.color,read), output(Tex,f.displayOutput,D3D12_RESOURCE_STATE_UNORDERED_ACCESS),
                     depth(Tex,f.depth,read), motion(Tex,f.velocity,read), reactive(Tex,f.reactive,read);
        const auto& c = f.constants;
        const sl::Extent input{0,0,UINT(c.screenSize.x),UINT(c.screenSize.y)};
        const sl::Extent display{0,0,UINT(c.displayMetrics.x),UINT(c.displayMetrics.y)};
        const sl::ResourceTag tags[]{
            {&color, sl::kBufferTypeScalingInputColor, UntilEvaluate, &input},
            {&output, sl::kBufferTypeScalingOutputColor, UntilEvaluate, &display},
            {&depth, sl::kBufferTypeDepth, UntilPresent, &input},
            {&motion, sl::kBufferTypeMotionVectors, UntilPresent, &input},
            {&reactive, sl::kBufferTypeBiasCurrentColorHint, UntilEvaluate, &input}};
        f.SetOutputWritable(true);
        const sl::BaseStructure* inputs[]{&viewport_};
        auto result = slSetTagForFrame(*token_, viewport_, tags, UINT(std::size(tags)), f.commands);
        if (result == Ok) result = slEvaluateFeature(sl::kFeatureDLSS, *token_, inputs, 1, f.commands);
        f.RestoreComputeBindings();
        f.SetOutputWritable(false);
        if (result != Ok) {
            log_ << "[Streamline] DLSS dispatch failed: " << sl::getResultAsStr(result) << '\n';
            evaluated_ = true; // NGX may already have allocated resources.
            return SRV_SceneColor;
        }
        if (!evaluated_) log_ << "[Streamline] slEvaluateFeature(DLSS) eOk\n";
        evaluated_ = true;
        return SRV_UpscaledColor;
    }
    void SetFrameGeneration(bool enabled, bool dynamic, UINT w, UINT h) override {
        if (!fgHooked_) return;
        if (!enabled && !fgInUse_) return;
        if (fgInUse_ == enabled && fgWidth_ == w && fgHeight_ == h && fgDynamic_ == dynamic) return;
        fgWidth_ = w;
        fgHeight_ = h;
        fgDynamic_ = dynamic;
        sl::DLSSGOptions o{};
        o.mode = enabled ? sl::DLSSGMode::eOn : sl::DLSSGMode::eOff;
        o.numFramesToGenerate = std::min(1u, fgMax_);
        if (dynamic) {
            o.flags = sl::DLSSGFlags::eDynamicResolutionEnabled;
            o.dynamicResWidth = w / 2;
            o.dynamicResHeight = h / 2;
        }
        Check(slDLSSGSetOptions(viewport_, o), "slDLSSGSetOptions");
        if (enabled != fgInUse_) log_ << "[Streamline] DLSS-G gameplay enabled=" << enabled << '\n';
        fgInUse_ = enabled;
    }
    void TagPresentation(const UpscaleFrame& f, ID3D12Resource* hudless, D3D12_RESOURCE_STATES state) override {
        if (!fgHooked_) return;
        const auto& c = f.constants;
        const sl::Extent render{0,0,UINT(c.screenSize.x),UINT(c.screenSize.y)};
        const sl::Extent display{0,0,UINT(c.displayMetrics.x),UINT(c.displayMetrics.y)};
        sl::Resource image(Tex,hudless,state), depth(Tex,f.depth,D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE),
                     motion(Tex,f.velocity,D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
        const sl::ResourceTag tags[]{
            {fgInUse_ ? &image : nullptr, sl::kBufferTypeHUDLessColor, UntilPresent, &display},
            {nullptr, sl::kBufferTypeUIColorAndAlpha, UntilPresent},
            {&depth, sl::kBufferTypeDepth, UntilPresent, &render},
            {&motion, sl::kBufferTypeMotionVectors, UntilPresent, &render},
            {nullptr, sl::kBufferTypeBackbuffer, UntilPresent, &display}};
        Check(slSetTagForFrame(*token_, viewport_, tags, fgInUse_ ? 5u : 2u, f.commands), "Tag DLSS-G inputs");
    }
    void FreeFrameGeneration() override {
        if (!fgHooked_) return;
        FgStats();
        SetFrameGeneration(false, false, 0, 0);
        Check(slFreeResources(sl::kFeatureDLSS_G, viewport_), "slFreeResources(DLSS-G)");
    }
    void Shutdown() override {
        if (!initialized_) return;
        const auto result = slShutdown();
        initialized_ = false;
        FlushMessages(log_);
        log_ << "[Streamline] slShutdown " << sl::getResultAsStr(result) << '\n';
    }
};
}
std::unique_ptr<StreamlineBackend> StreamlineBackend::Open(const std::filesystem::path& dir, std::ostream& log) {
    auto backend = std::make_unique<StreamlineUpscaler>(log);
    if (backend->Load(dir)) return backend;
    log << "[Streamline] Signed runtime unavailable\n";
    return {};
}
}
#else
namespace ww {
std::unique_ptr<StreamlineBackend> StreamlineBackend::Open(const std::filesystem::path&, std::ostream&) { return {}; }
}
#endif
