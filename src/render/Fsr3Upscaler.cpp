#include "Fsr3Upscaler.h"
#ifdef WW_HAS_FFX_API
#include <ffx_api_loader.h>
#include <dx12/ffx_api_dx12.h>
#include <ffx_upscale.h>
#include <algorithm>
#include <vector>

namespace ww {
namespace {
class FidelityFx final : public Fsr3Upscaler {
public:
    FidelityFx(ID3D12Device* device, std::ostream& log) : device_(device), log_(log) {}
    ~FidelityFx() override {
        ReleaseContext();
        if (module_) FreeLibrary(module_);
    }
    bool Load(const std::filesystem::path& dir) {
        if (!std::filesystem::exists(dir / L"amd_fidelityfx_upscaler_dx12.dll")) return false;
        module_ = LoadLibraryW((dir / L"amd_fidelityfx_loader_dx12.dll").c_str());
        if (!module_) return false;
        ffxLoadFunctions(&api_, module_);
        if (!api_.Query || !api_.Dispatch || !api_.CreateContext || !api_.DestroyContext) return false;
        uint64_t count = 0;
        ffxQueryDescGetVersions q{{FFX_API_QUERY_DESC_TYPE_GET_VERSIONS}, FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE,
                                  device_, &count};
        if (api_.Query(nullptr, &q.header) || !count) return false;
        std::vector<uint64_t> ids(count);
        std::vector<const char*> names(count);
        q.versionIds = ids.data();
        q.versionNames = names.data();
        if (api_.Query(nullptr, &q.header)) return false;
        for (size_t i = 0; i < count; ++i) {
            if (names[i] && std::string_view(names[i]).find("3.1.") != std::string_view::npos) {
                provider_ = ids[i];
                log_ << "[FidelityFX] Available provider: " << names[i] << '\n';
                return true;
            }
        }
        return false;
    }
    bool Configure(UINT maxW, UINT maxH, UINT outW, UINT outH, bool dynamic) override {
        ReleaseContext();
        ffxOverrideVersion provider{{FFX_API_DESC_TYPE_OVERRIDE_VERSION}, provider_};
        ffxCreateBackendDX12Desc backend{{FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12, &provider.header}, device_};
        ffxCreateContextDescUpscaleVersion version{{FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION, &backend.header},
                                                    FFX_UPSCALER_VERSION};
        ffxCreateContextDescUpscale create{{FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE, &version.header}};
        create.flags = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE | FFX_UPSCALE_ENABLE_DEPTH_INVERTED |
                       FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
        if (dynamic) create.flags |= FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION;
        create.maxRenderSize = {maxW, maxH};
        create.maxUpscaleSize = {outW, outH};
        const auto result = api_.CreateContext(&context_, &create.header, nullptr);
        if (result) {
            log_ << "[FidelityFX] CreateContext failed: " << result << '\n';
            return false;
        }
        ffxQueryGetProviderVersion q{{FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION}};
        if (!api_.Query(&context_, &q.header) && q.versionName)
            log_ << "[FidelityFX] Active upscaler provider: " << q.versionName << '\n';
        return true;
    }
    void ReleaseContext() override {
        if (context_) api_.DestroyContext(&context_, nullptr);
        context_ = nullptr;
    }
    RenderSlot Record(const UpscaleFrame& f) override {
        const auto& c = f.constants;
        ffxDispatchDescUpscale d{{FFX_API_DISPATCH_DESC_TYPE_UPSCALE}};
        d.commandList = f.commands;
        // The renderer leaves all four inputs in ALL_SHADER_RESOURCE. Report both read bits
        // so FidelityFX can accurately restore any resource it transitions internally.
        constexpr auto read = FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ;
        d.color = ffxApiGetResourceDX12(f.color, read);
        d.depth = ffxApiGetResourceDX12(f.depth, read);
        d.motionVectors = ffxApiGetResourceDX12(f.velocity, read);
        d.reactive = ffxApiGetResourceDX12(f.reactive, read);
        d.output = ffxApiGetResourceDX12(f.displayOutput, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
        // FSR samples the low-resolution input at UV + jitter / renderSize.
        d.jitterOffset = {c.jitterParams.x, c.jitterParams.y};
        d.motionVectorScale = {c.screenSize.x, c.screenSize.y};
        d.renderSize = {UINT(c.screenSize.x), UINT(c.screenSize.y)};
        d.upscaleSize = {UINT(c.displayMetrics.x), UINT(c.displayMetrics.y)};
        d.enableSharpening = c.gradeMisc.y > 0.01f;
        d.sharpness = std::clamp(c.gradeMisc.y, 0.0f, 1.0f);
        d.frameTimeDelta = std::max(c.dt * 1000.0f, 0.1f);
        d.preExposure = 1;
        d.reset = c.taaParams.z < 0.5f;
        d.cameraNear = 0.35f;
        d.cameraFar = 32000;
        d.cameraFovAngleVertical = c.fovY;
        d.viewSpaceToMetersFactor = 1;
        f.SetOutputWritable(true);
        const auto result = api_.Dispatch(&context_, &d.header);
        f.RestoreComputeBindings();
        f.SetOutputWritable(false);
        if (result) {
            log_ << "[FidelityFX] Dispatch failed: " << result << '\n';
            return SRV_SceneColor;
        }
        return SRV_UpscaledColor;
    }
private:
    HMODULE module_{};
    ffxFunctions api_{};
    ffxContext context_{};
    uint64_t provider_{};
    ID3D12Device* device_;
    std::ostream& log_;
};
}
std::unique_ptr<Fsr3Upscaler> Fsr3Upscaler::Open(const std::filesystem::path& dir, ID3D12Device* device,
                                                 std::ostream& log) {
    auto backend = std::make_unique<FidelityFx>(device, log);
    if (backend->Load(dir)) return backend;
    log << "[FidelityFX] FSR 3.1 provider unavailable\n";
    return {};
}
}
#else
namespace ww {
std::unique_ptr<Fsr3Upscaler> Fsr3Upscaler::Open(const std::filesystem::path&, ID3D12Device*, std::ostream&) { return {}; }
}
#endif
