#include "../src/render/TextureUtil.h"
#include "../src/render/GpuCullMath.h"
#include "../src/render/DdsLoader.h"
#include "../src/assets/GltfLoader.h"
#include "../src/render/DdgiMath.h"
#include "../src/render/AtmosphereMath.h"
#include "../src/render/OceanFftMath.h"
#include "../src/world/WeatherSystem.h"
#include "../src/world/SceneLight.h"
#include "../src/world/CityWorld.h"
#include "../src/core/Screenshot.h"
#include "../src/core/Settings.h"
#include "../src/render/UpscaleMath.h"
#include <bit>
#include <cstring>
#include <fstream>
#include "NeonFlightTests.inl"
#include "StreetLifeTests.inl"
#include "PaceTraceTests.inl"
#include "ControlReview.inl"
#include "PhotoInputTests.inl"
#include "MenuTests.inl"
#include "WestCircuitTests.inl"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace ww;

void Require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error("TEST FAILED: " + message);
}

void TestPbrSubmeshes() {
    // Three primitives share attributes: full PBR, a different normal, and no material.
    std::string json = R"({
      "asset": {"version":"2.0"},
      "buffers": [{"byteLength":198}],
      "bufferViews": [{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":24},{"buffer":0,"byteOffset":60,"byteLength":69},{"buffer":0,"byteOffset":129,"byteLength":69}],
      "accessors": [{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},{"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"}],
      "images": [{"bufferView":2,"mimeType":"image/png"},{"bufferView":3,"mimeType":"image/png"}],
      "textures": [{"source":0},{"source":1}],
      "materials": [{"pbrMetallicRoughness":{"roughnessFactor":0.6,"metallicFactor":0.2,"metallicRoughnessTexture":{"index":0}},"normalTexture":{"index":0},"occlusionTexture":{"index":0},"emissiveTexture":{"index":0},"emissiveFactor":[0.2,0.1,0.3]},{"normalTexture":{"index":1}}],
      "nodes": [{"mesh":0}],
      "meshes": [{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"material":0},{"attributes":{"POSITION":0,"TEXCOORD_0":1},"material":1},{"attributes":{"POSITION":0,"TEXCOORD_0":1}}]}],
      "scenes": [{"nodes":[0]}],
      "scene": 0
    })";
    while (json.size()%4) json.push_back(' ');
    const uint8_t png[]{
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,
        0,0,0,1,8,2,0,0,0,144,119,83,222,0,0,0,12,73,68,65,
        84,120,156,99,80,136,154,11,0,1,181,1,24,35,138,57,196,0,0,0,
        0,73,69,78,68,174,66,96,130,137,80,78,71,13,10,26,10,0,0,0,
        13,73,72,68,82,0,0,0,1,0,0,0,1,8,2,0,0,0,144,119,
        83,222,0,0,0,12,73,68,65,84,120,156,99,216,30,103,1,0,3,29,
        1,78,76,176,110,8,0,0,0,0,73,69,78,68,174,66,96,130};
    const float triangle[]{0,0,0,1,0,0,0,1,0, 0,0,1,0,0,1};
    std::vector<uint8_t> bin((sizeof(triangle)+sizeof(png)+3)&~size_t(3));
    std::memcpy(bin.data(),triangle,sizeof(triangle));
    std::memcpy(bin.data()+sizeof(triangle),png,sizeof(png));
    const auto path=std::filesystem::temp_directory_path()/std::format("ww-pbr-{}.glb",GetCurrentProcessId());
    struct Cleanup { std::filesystem::path path; ~Cleanup(){std::error_code e;std::filesystem::remove(path,e);} } cleanup{path};
    {
        std::ofstream f(path,std::ios::binary);
        const uint32_t hdr[]{0x46546c67,2,uint32_t(28+json.size()+bin.size()),uint32_t(json.size()),0x4e4f534a};
        const uint32_t chunk[]{uint32_t(bin.size()),0x004e4942};
        f.write(reinterpret_cast<const char*>(hdr),sizeof(hdr)).write(json.data(),json.size());
        f.write(reinterpret_cast<const char*>(chunk),sizeof(chunk)).write(reinterpret_cast<const char*>(bin.data()),bin.size());
    }
    const auto m=LoadGltfModel(path);
    Require(m.submeshes.size()==3 && !m.PbrTexture(-1) && m.submeshes[2].indexOffset==6 &&
            m.submeshes[2].materialIndex==-1 && !m.submeshes[2].hasNormalTex,"untextured last primitive");
    const auto* second=m.PbrTexture(m.submeshes[1].textureIndices[0]);
    Require(m.submeshes[1].indexOffset==3 && second && second->rgba8[0]==183,"second material resolves its own normal");
    const auto& s=m.submeshes[0];
    Require(s.indexOffset==0 && s.indexCount==3 && s.materialIndex==0 && s.roughnessFactor==.6f &&
            s.metallicFactor==.2f && s.emissiveFactor.z==.3f && s.hasNormalTex && s.hasMetallicRoughnessTex &&
            s.hasOcclusionTex && s.hasEmissiveTex,"glTF primitive PBR factors and references");
    for (auto* t : {&m.normalTexture,&m.metallicRoughnessTexture,&m.occlusionTexture,&m.emissiveTexture})
        Require(t->valid && t->width==1 && t->rgba8[2]==157,"embedded WIC texture");
    const auto metadata=LoadGltfModel(path,{false,false,false});
    Require(metadata.submeshes[0].hasNormalTex && !metadata.normalTexture.valid,"metadata only PBR");
}

void TestPhase5Resources() {
    Require(sizeof(FrameConstants)==2304 && offsetof(FrameConstants,phase5Params)==1408 &&
            offsetof(FrameConstants,hizParams)==1456 && offsetof(FrameConstants,raceInfo)==1472,"Phase 5 frame ABI");
    XMFLOAT4X4 vp;
    XMStoreFloat4x4(&vp,XMMatrixPerspectiveFovLH(1.2f,1.77f,1000.f,.1f));
    const auto project = [&](float x,float z,float r) {
        return ProjectHiZSphere(vp,{x,0,z},r,1024,512,10,{1/1373.f,1/779.f});
    };
    const auto behind=project(1,20,1), front=project(1,5,1);
    const float wall=vp._33+vp._43/10;
    Require(behind && behind->mip>0 && HiZOccluded(behind,{wall,wall,wall,wall}),"sphere behind wall");
    Require(front && !HiZOccluded(front,{wall,wall,wall,wall}),"sphere in front");
    Require(!project(0,.3f,.25f) && !project(0,-1,.1f),"near plane straddler and behind eye");
    Require(!HiZOccluded(behind,{wall,0,wall,wall}),"uncovered reverse-Z corner keeps prop visible");
    for (float angle=0; angle<6.28f; angle+=.1f) {
        const auto q=XMVector3TransformCoord(XMVectorSet(1+std::cos(angle),0,20+std::sin(angle),1),XMLoadFloat4x4(&vp));
        const float u=XMVectorGetX(q)*.5f+.5f;
        Require(u>=behind->lo.x && u<=behind->hi.x && XMVectorGetZ(q)<=behind->nearestDepth+1e-7f,"conservative silhouette");
    }

    for (auto format : {DXGI_FORMAT_BC7_UNORM,DXGI_FORMAT_BC5_UNORM}) {
        // Odd 7x5 -> 3x2 -> 1x1: four blocks, then one block each.
        std::vector<uint8_t> data(148+96);
        const auto word=[&](size_t at,uint32_t v){std::memcpy(data.data()+at,&v,4);};
        word(0,0x20534444); word(4,124); word(8,0xa1007); word(12,5); word(16,7); word(28,3);
        word(76,32); word(80,4); word(84,0x30315844); word(108,0x401008);
        word(128,format); word(132,3); word(140,1);
        for (size_t i=148;i<data.size();++i) data[i]=uint8_t(i-148);
        const auto image=ParseDds(data);
        Require(image.format==format && image.mips.size()==3 && image.mips[0].size()==64 &&
                image.mips[1].front()==64 && image.mips[2].front()==80,"DDS block mip offsets");
        const auto rejects=[&] {
            try { (void)ParseDds(data); return false; } catch (const std::runtime_error&) {return true;}
        };
        word(140,0); Require(rejects(),"invalid DX10 array"); word(140,1);
        word(28,31); Require(rejects(),"invalid DDS mip count"); word(28,3);
        data.pop_back(); Require(rejects(),"truncated DDS blocks");
        data.resize(15); Require(rejects(),"truncated DDS header");
    }

}

void TestAtmosphereVolumes() {
    Require(sizeof(FrameConstants) == 2304 && offsetof(FrameConstants, atmosPhase4Params) == 1312,
            "Phase 4 frame ABI");
    const auto f = FroxelDepthParams();
    float last = -1.f;
    for (int i = 0; i < 64; ++i) {
        const float z = f.x * std::pow(f.y / f.x, float(i) / 63.f);
        const float slice = std::log(z) * f.z + f.w;
        Require(slice > last && std::abs(slice - float(i)) < 1e-4f, "froxel logarithmic slice");
        last = slice;
    }
    Require(f.x == 0.5f && f.y == 480.f, "froxel distance endpoints");
    const auto a = CloudShadowSnap({-25.f,720.f,50.f});
    const auto b = CloudShadowSnap({-19.f,730.f,44.f});
    const auto c = CloudShadowSnap({-18.f,710.f,43.f});
    Require(a.x == b.x && a.z == b.z && c.x == a.x+12.5f && c.z == a.z-12.5f,
            "shadow projection remains stable between texel boundaries");
}

void TestPhase3Lighting() {
    for (float x : {-1.f, -0.001f, 0.f, 0.001f, 1.f})
        for (float y : {-1.f, -0.001f, 0.f, 0.001f, 1.f})
            for (float z : {-1.f, 0.f, 1.f}) {
                if (x == 0 && y == 0 && z == 0) continue;
                const auto n = XMVector3Normalize(XMVectorSet(x,y,z,0));
                XMFLOAT3 direction;
                XMStoreFloat3(&direction, n);
                const auto decoded = OctDecode(OctEncode(direction));
                Require(XMVectorGetX(XMVector3Length(n - XMLoadFloat3(&decoded))) < 1e-3f,
                        "octahedral encode/decode including the south pole and fold");
            }
    const auto a = UpdateDdgiCascade({}, {-0.1f,-100,6.1f}, 4, true);
    Require(a.needsFullReset && a.originCell.x == -9 && a.originCell.y == -12 && a.originCell.z == -7 &&
            a.worldOrigin.x == -36 && a.worldOrigin.y == -48, "DDGI floor snap and ground clamp");
    const auto b = UpdateDdgiCascade(a.originCell, {0.1f,-100,6.1f}, 4, false);
    Require(!b.needsFullReset && b.scrollDelta.x == 1 && b.scrollDelta.y == 0 && b.scrollDelta.z == 0,
            "one cell scroll retains the toroidal history");
    for (int x = 0; x < 15; ++x)
        Require(((b.originCell.x+x)&15) == ((a.originCell.x+x+1)&15), "overlap keeps physical probe index");
    Require(UpdateDdgiCascade(b.originCell, {16.1f,-100,6.1f}, 4, false).needsFullReset, "four-cell teleport");
    DdgiSchedule schedule;
    for (unsigned f = 0; f < 10; ++f) {
        constexpr unsigned masks[]{1,2,1,4};
        const auto u = ScheduleDdgi(schedule, {}, f, true, f != 0);
        Require(u.mask == (f < 3 ? 7u : masks[f%4]) && u.hasBounceHistory == (f != 0),
                "all cascades warm up from previous lighting then enter the near-weighted rotation");
    }
    const auto jump = ScheduleDdgi(schedule, {600,0,0}, 10, true, true);
    Require(jump.replaceAll && !jump.hasBounceHistory, "teleport excludes unrelated bounce history");
    Require(ScheduleDdgi(schedule, {}, 11, false, true).mask == 0 &&
            !ScheduleDdgi(schedule, {}, 12, true, true).hasBounceHistory, "next-frame DDGI switch");

    const auto depth = ClusterDepthParams();
    Require(ClusterDepthSlice(depth.x) == 0 && ClusterDepthSlice(depth.y) == 23, "cluster depth endpoints");
    for (unsigned i = 0; i < ClusterDepth; ++i)
        Require(ClusterDepthSlice(depth.x * std::exp((float(i)+0.5f)/depth.z)) == i, "ordered exponential Z slices");

    std::vector<SceneLight> street(MaxSceneLights + 9);
    for (size_t i = 0; i < street.size(); ++i) {
        street[i].position = {float(i) * 10.f, 5.f, 0.f};
        street[i].radius = 20.f;
        street[i].color = {0.2f, 0.9f, 1.0f};
        street[i].intensity = 5.0f;
    }
    const auto capped = SelectActiveSceneLights(street, {20000.f, 0.f, 0.f});
    Require(capped.size() == MaxSceneLights && std::ranges::all_of(capped, [](const SceneLight& l) {
        return l.position.x >= 90.f;
    }), "cap keeps nearest 1024 city lights");
}

void TestPhase3Geometry() {
    Require(sizeof(FrameConstants) == 2304 && offsetof(FrameConstants, rtPhase3Params) == 1184,
            "Phase 3 constant-buffer ABI");
}

void TestNoiseLut() {
    const auto lut = GenerateNoiseLutRGBA8();
    Require(lut.size() == 256u * 256u * 4u && lut == GenerateNoiseLutRGBA8(), "Noise LUT dimensions and deterministic bake");
    std::array<unsigned, 4> sums{};
    unsigned lo = 255, hi = 0;
    for (size_t i = 0; i < lut.size(); i += 4) {
        lo = std::min(lo, unsigned(lut[i]));
        hi = std::max(hi, unsigned(lut[i]));
        for (size_t c = 0; c < 4; ++c) sums[c] += lut[i + c];
    }
    Require(lo == 0 && hi == 255, "Base noise spans both UNORM endpoints");
    for (unsigned sum : sums) Require(std::abs(sum / (65536.0 * 255.0) - 0.5) < 0.002, "Centered noise and gradients");
    // Every base knot is a knot of octave two as well. Its analytic derivative vanishes in that axis.
    for (unsigned t = 0; t < 256; ++t) for (unsigned knot = 0; knot < 256; knot += 16) {
        Require(lut[(t * 256 + knot) * 4 + 2] == 128 && lut[(knot * 256 + t) * 4 + 3] == 128,
                "Zero slope at periodic cubic knots, including the wrap seam");
    }
    std::cout << "Noise LUT deterministic range, mean and periodic gradient checks passed\n";
}

void TestUpscaleMath() {
    std::cout << "Upscale resolution, temporal sampling and DRS hysteresis...\n";
    using Q = UpscaleQuality;
    Require(ComputeRenderResolution(3840,2160,Q::NativeAA) == RenderResolution{3840,2160}, "4K native AA");
    Require(ComputeRenderResolution(3840,2160,Q::Quality) == RenderResolution{2560,1440}, "4K quality");
    const auto [w,h] = ComputeRenderResolution(3840,2160,Q::Balanced);
    Require(w % 2 == 0 && h % 2 == 0 && std::abs(int(w)-2260) <= 2 && std::abs(int(h)-1270) <= 2, "4K balanced");
    Require(ComputeRenderResolution(3840,2160,Q::Performance) == RenderResolution{1920,1080}, "4K performance");
    Require(ComputeRenderResolution(1920,1080,Q::Quality) == RenderResolution{1280,720}, "1080p quality");
    Require(ComputeRenderResolution(1920,1080,Q::Performance) == RenderResolution{960,540}, "1080p performance");
    for (float scale : {0.1f, 0.5f, 0.73f, 1.0f, 1.1f}) {
        const auto size = ComputeRenderResolution(1920,1080,Q::Dynamic,scale);
        Require(size.width % 8 == 0 && size.height % 8 == 0 && size.width >= 960 && size.width <= 1920
                && size.height >= 540 && size.height <= 1080, "DRS quantization and bounds");
    }
    Require(ComputeRenderResolution(1920,1080,Q::Dynamic,0) == RenderResolution{960,544}
         && ComputeRenderResolution(1920,1080,Q::Dynamic,2) == RenderResolution{1920,1080}, "DRS endpoints");
    for (const auto& [render, phases] : {std::pair{1920u,8u}, {1280u,18u}, {960u,32u}}) {
        Require(ComputeJitterPhaseCount(render,1920) == phases, "jitter phase count");
        for (unsigned i = 0; i < phases; ++i) {
            auto j = ComputeHaltonJitter(i,phases), repeat = ComputeHaltonJitter(i+phases,phases);
            Require(std::abs(j.x) <= 0.5f && std::abs(j.y) <= 0.5f && j.x == repeat.x && j.y == repeat.y,
                    "centered periodic Halton sequence");
        }
    }
    Require(ComputeMipLodBias(1920,1920) == 0 && ComputeMipLodBias(960,1920) == -1
        && std::abs(ComputeMipLodBias(1280,1920) + std::log2(1.5f)) < 1e-6f, "temporal mip bias");
    Require(UpdateDynamicScale(0.8f,17,16.7f) == 0.8f && UpdateDynamicScale(0.8f,19,16.7f) < 0.8f
        && UpdateDynamicScale(0.8f,13,16.7f) > 0.8f && UpdateDynamicScale(0.5f,30,16.7f) == 0.5f
        && UpdateDynamicScale(1,10,16.7f) == 1, "DRS deadband, overload and recovery");
}

void TestPhase2Settings() {
    std::cout << "Phase 2 settings, live controls and legacy migration...\n";
    const auto path = std::filesystem::temp_directory_path() / std::format(L"Nightline-p2-{}.ini", GetCurrentProcessId());
    struct Cleanup { std::filesystem::path path; ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); } } cleanup{path};
    for (bool enabled : {false,true}) {
        std::ofstream(path) << "taaEnabled=" << std::boolalpha << enabled;
        const auto legacy = LoadSettings(path);
        Require(legacy.taaEnabled == enabled && legacy.upscaler == (enabled ? UpscalerMode::Taau : UpscalerMode::Off),
                "legacy TAA migration");
    }
    RenderCapabilities caps;
    Require(ResolveUpscaler(UpscalerMode::Dlss, caps) == UpscalerMode::Taau, "no SDK fallback");
    caps.fsr3Supported = true;
    Require(ResolveUpscaler(UpscalerMode::Dlss, caps) == UpscalerMode::Fsr3, "DLSS fallback to FSR");
    Require(ResolveUpscaler(UpscalerMode::Off, caps) == UpscalerMode::Off, "preserve native FXAA");
    Require(!ParseReflexMode(L"invalid"), "invalid Reflex argument");
    for (auto value : {L"off", L"on", L"boost"}) {
        for (bool fg : {false, true}) {
            GameSettings parsed;
            parsed.reflexMode = ParseReflexMode(value).value();
            parsed.dlssFrameGen = fg;
            SaveSettings(path, parsed);
            Require(LoadSettings(path) == parsed, "Reflex and frame generation persistence");
            Require(EffectiveReflex(parsed.reflexMode, fg) ==
                (fg && parsed.reflexMode == ReflexMode::Off ? ReflexMode::On : parsed.reflexMode), "FG Reflex minimum");
        }
    }
    GameSettings s;
    s.SetUpscaler(UpscalerMode::Dlss);
    s.upscaleQuality = UpscaleQuality::Dynamic;
    s.reflexMode = ReflexMode::OnPlusBoost;
    s.motionBlurStrength = 0.67f;
    s.vrsEnabled = true;
    Require(PendingRestartLabels({}, s).empty(), "Phase 2 live controls");
    s.dlssFrameGen = true;
    Require(PendingRestartLabels({}, s) == std::vector<std::wstring>{L"DLSS 帧生成"}, "frame generation restart");
    SaveSettings(path,s);
    std::ofstream(path,std::ios::app) << "taaEnabled=false\n";
    Require(LoadSettings(path) == s, "explicit upscaler wins regardless of legacy key order");
}

void TestOceanStockham() {
    using namespace ocean;
    double maxError = 0;
    for (unsigned sample = 0; sample < 3; ++sample) {
        Line modes{};
        if (sample == 0) modes[0] = Resolution;
        if (sample == 1) modes[7] = modes[Resolution-7] = Resolution*.5;
        if (sample == 2) for (unsigned i=0; i<Resolution; ++i)
            modes[i] = {std::sin(i*.71f),std::cos(i*.31f)};
        const auto result = InverseStockham(modes);
        for (unsigned x=0; x<Resolution; ++x) {
            std::complex<double> sum{};
            for (unsigned k=0; k<Resolution; ++k)
                sum += std::complex<double>(modes[k])*std::polar(1.,Tau*x*k/Resolution);
            maxError = std::max(maxError,std::abs(std::complex<double>(result[x])-sum/double(Resolution)));
        }
    }
    Require(maxError < 1e-4, "256-point Stockham impulse, cosine and complex DFT agreement");
    const double peak = 22.*std::cbrt(9.81*9.81/(12.*60000.));
    Require(Jonswap(peak,12) > Jonswap(peak*1.5,12) && Jonswap(0,12)==0, "JONSWAP peak");
    std::cout << "Stockham IFFT max absolute error " << maxError << '\n';
}

void TestWeatherTransitions() {
    WeatherSystem weather;
    weather.SetImmediate(WeatherMode::Clear, .5f);
    const auto evolve = [&](WeatherMode mode, float altitude) {
        for (int i=0; i<600; ++i) weather.Update(1.f/60, mode, {0,altitude,0}, .5f, i/60.f);
    };
    evolve(WeatherMode::Storm, 30);
    const auto& s = weather.State();
    Require(s.rainIntensity>.95f && s.wetness>.95f && s.windEnergy>.5f && s.oceanChoppiness>1.8f, "Storm builds");
    evolve(WeatherMode::Storm, 680);
    Require(s.snowIntensity==0 && s.rainIntensity>.95f, "Storm rain persists above the west circuit");
    FrameConstants storm{};
    storm.windEnergy=.16f;
    weather.Apply(storm);
    Require(storm.windEnergy==.16f,"Weather does not refill the HUD boost gauge");
    evolve(WeatherMode::Clear, 30);
    Require(s.rainbowIntensity>.1f && s.recentRainTimer>30, "Clearing storm produces a daylight rainbow");
    for (int i=0; i<5; ++i) evolve(WeatherMode::Clear,30);
    Require(s.rainbowIntensity<.01f && s.recentRainTimer==0, "Post-rain bow expires");
    weather.SetImmediate(WeatherMode::Storm,.5f);
    int flashes = 0;
    bool bright = false;
    for (int i=0; i<150; ++i) {
        weather.Update(.01f,WeatherMode::Storm,{5,20,10},.5f,i*.01f,{1,0,0});
        bool peak = s.lightningFlash>.8f;
        if (peak && !bright) ++flashes;
        bright = peak;
    }
    Require(flashes==2 && s.lightningPos.x>305.f,"Double lightning pulse ahead of camera");
    weather.SetImmediate(WeatherMode::AlpineSnow,.5f);
    Require(s.snowIntensity>.8f && s.rainIntensity==0, "Immediate snowfall");
    weather.SetImmediate(WeatherMode::Rain,.5f);
    Require(s.rainIntensity>.7f && s.snowIntensity==0, "Immediate rainfall");
    weather.Update(.1f,WeatherMode::Clear,{},-.2f,0);
    Require(s.rainbowIntensity==0, "No night rainbow");
}

void TestSettingsPersistenceAndRestartDiff() {
    std::cout << "Settings persistence, clamping and restart tracking...\n";
    namespace fs = std::filesystem;
    const auto path = fs::temp_directory_path() / std::format(L"Nightline-settings-{}.ini", GetCurrentProcessId());
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove(path, ec); } } cleanup{path};
    const GameSettings applied{};
    Require(LoadSettings(path.parent_path() / (path.filename().wstring() + L".missing")) == applied,
            "missing settings use defaults");
    GameSettings s;
    for (const auto& slider : OpticalSliders) s.*slider.field = std::lerp(slider.low, slider.high, 0.37f);
    Require(s.contactShadows && s.ddgiEnabled && s.clusteredLights, "Phase 3 lighting defaults");
    s.contactShadows = s.ddgiEnabled = s.clusteredLights = false;
    s.autoExposure = s.showHud = s.vsync = false;
    s.fullscreen = true;
    s.dofMode = DofMode::AlwaysOn;
    Require(PendingRestartLabels(applied, s).empty(), "all real-time controls avoid the restart banner");

    for (bool contact : {false, true}) for (bool ddgi : {false, true}) for (bool clustered : {false, true}) {
        s.clusteredLights = clustered;
        s.contactShadows = contact;
        s.ddgiEnabled = ddgi;
        SaveSettings(path, s);
        Require(LoadSettings(path) == s, "all three lighting switches independently round trip");
    }
    for (auto name : WeatherNames) {
        s.weather = ParseWeatherMode(name).value();
        SaveSettings(path, s);
        Require(LoadSettings(path)==s && PendingRestartLabels(applied,s).empty(), "Weather settings round trip live");
    }
    Require(!s.rvtEnabled && !s.decalsEnabled && !s.gpuCulling && s.parallaxOcclusion, "Nightline live defaults");
    for (unsigned mask=0; mask<16; ++mask) {
        s.rvtEnabled = (mask&4)!=0;
        s.decalsEnabled = (mask&8)!=0;
        s.gpuCulling = (mask&1)!=0;
        s.parallaxOcclusion = (mask&2)!=0;
        SaveSettings(path,s);
        Require(s==LoadSettings(path) && PendingRestartLabels(applied,s).empty(),"independent Phase 5 live switches");
    }
    Require(s.physicalAtmosphere && s.froxelFog && s.cloudShadows, "Phase 4 defaults");
    for (unsigned mask = 0; mask < 8; ++mask) {
        s.physicalAtmosphere = (mask & 1) != 0;
        s.froxelFog = (mask & 2) != 0;
        s.cloudShadows = (mask & 4) != 0;
        SaveSettings(path, s);
        Require(LoadSettings(path) == s && PendingRestartLabels(applied, s).empty(), "live atmosphere switches round trip");
    }
    s.dxrEnabled = false;
    s.SetUpscaler(UpscalerMode::Off);
    s.dlssFrameGen = true;
    s.hdrMode = HdrMode::ForceOff;
    s.launchWidth = 2560;
    s.launchHeight = 1440;
    s.muteAudio = true;
    const std::vector<std::wstring> expected{L"DXR 硬件光追", L"DLSS 帧生成", L"HDR10 输出", L"启动分辨率"};
    Require(PendingRestartLabels(applied, s) == expected, "four restart labels in display order");
    SaveSettings(path, s);
    Require(LoadSettings(path) == s, "every saved setting round trips");
    Require(PendingRestartLabels(LoadSettings(path), s).empty(), "relaunch starts with no pending changes");
    s.dxrEnabled = applied.dxrEnabled;
    s.SetUpscaler(applied.upscaler);
    s.dlssFrameGen = applied.dlssFrameGen;
    s.hdrMode = applied.hdrMode;
    s.muteAudio = applied.muteAudio;
    s.launchWidth = applied.launchWidth;
    Require(PendingRestartLabels(applied, s) == std::vector<std::wstring>{L"启动分辨率"}, "height alone counts once");
    s.launchHeight = applied.launchHeight;
    Require(PendingRestartLabels(applied, s).empty(), "reverting all four clears banner");
    SaveSettings(path, s);
    {
        std::ofstream append(path, std::ios::app);
        append << "\n# comment\n; comment\nunknownKey=17\n bloomScale = 100 ; clamp\n"
                  "exposureEvBias=-100\nlensFlareStrength=nan\nlutStrength=bad\nlaunchHeight=99999\n";
    }
    auto clamped = s;
    clamped.bloomScale = 2.5f;
    clamped.exposureEvBias = -1.5f;
    clamped.launchHeight = 16384;
    Require(LoadSettings(path) == clamped, "clamp ranges and ignore comments, malformed and unknown values");
}

void TestOpticalPostMath() {
    std::cout << "AgX, ST.2084 and 32-cube film grades...\n";
    using RGB = std::array<double, 3>;
    const auto agx = [](RGB v) {
        const auto transform = [](const RGB& c, const RGB& row) {
            return c[0]*row[0] + c[1]*row[1] + c[2]*row[2];
        };
        for (double& x : v) x *= 1.65;
        RGB inset{transform(v, {0.842479062, 0.078433600, 0.079223745}),
                  transform(v, {0.042328242, 0.878468636, 0.079166127}),
                  transform(v, {0.042375655, 0.078433600, 0.879142974})};
        for (double& x : inset) {
            x = (std::clamp(std::log2(std::max(x, 1e-10)), -12.47393, 4.026069) + 12.47393) / 16.499999;
            x = ((((((15.5*x - 40.14)*x + 31.96)*x - 6.868)*x + 0.4298)*x + 0.1191)*x - 0.00232);
        }
        RGB outset{std::clamp(transform(inset, {1.196879005, -0.098020881, -0.099029744}), 0.0, 1.0),
                   std::clamp(transform(inset, {-0.052896852, 1.151903130, -0.098961177}), 0.0, 1.0),
                   std::clamp(transform(inset, {-0.052971636, -0.098043450, 1.151073673}), 0.0, 1.0)};
        const double luma = transform(outset, {0.2126, 0.7152, 0.0722});
        RGB c;
        for (size_t i = 0; i < 3; ++i) {
            const double p = std::clamp(luma + 1.38 * (std::pow(outset[i], 1.28) - luma), 0.0, 1.0);
            c[i] = std::pow(p, 2.2);
        }
        return c;
    };
    RGB prev{};
    for (const double value : {0.0, 0.18, 1.0, 4.0, 16.0}) {
        const RGB c = agx({value, value, value});
        for (size_t i = 0; i < 3; ++i) {
            Require(std::isfinite(c[i]) && c[i] >= prev[i], "AgX finite and monotonic");
            if (value == 0) Require(c[i] < 1e-5, "AgX black point");
        }
        if (value == 0.18)
            Require(std::abs(c[0]-c[1]) < 0.001 && std::abs(c[1]-c[2]) < 0.001, "AgX neutral grey");
        prev = c;
    }
    const RGB orange = agx({12.0, 4.0, 0.7});
    Require(orange[0] > orange[1] && orange[1] > orange[2], "AgX warm highlights");
    for (double nits : {1.0, 50.0, 220.0, 1000.0, 4000.0}) {
        const double p = std::pow(nits / 10000.0, 2610.0 / 16384.0);
        const double code = std::pow((3424.0 / 4096.0 + (2413.0 / 128.0)*p) /
                                     (1 + (2392.0 / 128.0)*p), 2523.0 / 32.0);
        Require(std::abs(Screenshot::DecodePQ(code) * 10000 - nits) < 0.05, "PQ round trip");
    }
    for (auto preset : {GradingLutPreset::Day, GradingLutPreset::Twilight, GradingLutPreset::Night}) {
        const auto lut = GenerateGradingLut32RGBA8(preset);
        Require(lut.size() == 32*32*32*4, "LUT size");
        for (int i = 1; i < 32; ++i) {
            const int stride = (32*32 + 32 + 1)*4;
            for (int ch = 0; ch < 3; ++ch) {
                const int delta = lut[i*stride+ch] - lut[(i-1)*stride+ch];
                Require(delta >= 0 && delta <= 16, "Smooth monotonic LUT diagonal");
            }
        }
    }
}

void TestReverseZProjection() {
    std::cout << "Reverse-Z projection, depth reconstruction and frustum bounds...\n";
    const auto projection = MakeReverseZPerspectiveFovLH(XMConvertToRadians(60.0f), 16.0f / 9.0f,
                                                          0.35f, 32000.0f);
    XMFLOAT4X4 proj;
    XMStoreFloat4x4(&proj, projection);
    Require(proj._33 < 0.0f && proj._43 > 0.0f, "Reverse-Z reconstruction has positive numerator and denominator");
    const auto clip = [&](float viewZ) {
        XMFLOAT4 result;
        XMStoreFloat4(&result, XMVector4Transform(XMVectorSet(0.0f, 0.0f, viewZ, 1.0f), projection));
        return result;
    };
    const auto ndcZ = [&](float viewZ) {
        const auto point = clip(viewZ);
        return point.z / point.w;
    };
    Require(std::abs(ndcZ(0.35f) - 1.0f) < 1e-5f, "Near plane maps to depth 1");
    Require(std::abs(ndcZ(32000.0f)) < 1e-5f, "Far plane maps to depth 0");
    for (const float viewZ : {0.5f, 10.0f, 500.0f, 12000.0f, 31000.0f}) {
        const float reconstructed = proj._43 / (ndcZ(viewZ) - proj._33);
        Require(std::abs(reconstructed - viewZ) / viewZ < 1e-4f, "Reverse-Z linear depth round-trip");
    }
    for (const float viewZ : {1.0f, 15000.0f}) {
        const auto point = clip(viewZ);
        Require(0.0f <= point.z && point.z <= point.w, "Clip-volume depth bounds accept interior points");
    }
    const auto tooNear = clip(0.1f);
    const auto tooFar = clip(35000.0f);
    Require(tooNear.z > tooNear.w, "Near plane rejects points before the frustum");
    Require(tooFar.z < 0.0f, "Far plane rejects points beyond the frustum");
}

bool IsFinite(XMFLOAT3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

void TestNightlineWorld(const CityWorld& city) {
    Require(!city.Meshes().empty() && !city.Colliders().empty() && !city.Lights().empty(),
            "Procedural city geometry, collision and lights");
    for (const auto& entry : city.Meshes()) {
        const auto& mesh = entry.mesh;
        Require(!mesh.vertices.empty() && !mesh.indices.empty() && mesh.indices.size() % 3 == 0,
                "Incomplete triangle mesh: " + entry.id);
        Require(std::ranges::all_of(mesh.vertices, [](const WorldVertex& v) {
            return IsFinite(v.position) && IsFinite(v.normal);
        }), "Invalid vertex position or normal: " + entry.id);
    }
    Require(!city.OceanMesh().indices.empty() && !city.BirdMesh().indices.empty() &&
            city.InitialBirds().size() == CityWorld::BirdCount, "Ocean and bird geometry");
    for (const auto& view : city.Vistas()) {
        Require(IsFinite(view.pos) && IsFinite(view.target) && IsFinite(view.witchPos) &&
                std::isfinite(view.witchYaw), "Invalid city camera: " + view.name);
    }
}

void TestCityTextures() {
    // Check the source tree explicitly so a parent installation can't mask an incomplete checkout.
    const auto dir = std::filesystem::path(u8"" __FILE__).parent_path().parent_path() / "assets/city/textures";
    const auto check = [&](const std::string& name, DXGI_FORMAT format, unsigned size = 512) {
        DdsImage image;
        try {
            image = LoadDds(dir / name);
        } catch (const std::exception& e) {
            throw std::runtime_error(name + ": " + e.what());
        }
        Require(image.format == format && image.width == size && image.height == size &&
                image.mips.size() == std::bit_width(size), "Unexpected DDS format, dimensions or mip count: " + name);
    };
    for (int i = 0; i < 6; ++i) {
        check(std::format("mat_albedo_{}.dds", i), DXGI_FORMAT_BC7_UNORM_SRGB);
        check(std::format("mat_normal_{}.dds", i), DXGI_FORMAT_BC5_UNORM);
        check(std::format("mat_rmah_{}.dds", i), DXGI_FORMAT_BC7_UNORM);
    }
    for (int i = 0; i < 12; ++i)
        check(std::format("interior_{:02}.dds", i), DXGI_FORMAT_BC7_UNORM_SRGB);
    check("skyline_atlas.dds", DXGI_FORMAT_BC7_UNORM_SRGB, 4096);
    check("market_atlas.dds", DXGI_FORMAT_BC7_UNORM_SRGB, 4096);
    std::cout << "Loaded and checked all 32 Nightline city textures\n";
}
} // namespace

int main() {
    try {
        TestCityTextures();
        TestNightlineMenu();
        TestControlReview();
        TestPhotoInput();
        TestPaceTrace();
        {
            const ww::CityWorld metropolis;
            TestNightlineWorld(metropolis);
            TestStreetLife(metropolis);
            TestNeonFlight(metropolis.Colliders());
            TestWestCircuit(metropolis.Colliders());
        }
        TestNoiseLut();
        TestPhase5Resources();
        TestPbrSubmeshes();
        TestAtmosphereVolumes();
        TestOceanStockham();
        TestWeatherTransitions();
        TestPhase3Geometry();
        TestPhase3Lighting();
        TestSettingsPersistenceAndRestartDiff();
        TestUpscaleMath();
        TestPhase2Settings();
        TestOpticalPostMath();
        TestReverseZProjection();
        std::cout << "All Nightline tests passed!\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
