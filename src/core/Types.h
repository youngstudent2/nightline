#pragma once

#include <DirectXMath.h>
#include <Windows.h>
#include <cstddef>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

namespace ww {
using namespace DirectX;

inline XMMATRIX MakeReverseZPerspectiveFovLH(float fovY, float aspect,
                                             float nearZ = 0.35f, float farZ = 32000.0f) noexcept {
    return XMMatrixPerspectiveFovLH(fovY, aspect, farZ, nearZ);
}

// DirectXMath matrices are stored untransposed. HLSL uses row_major and mul(v, M).
struct alignas(256) FrameConstants {
    XMFLOAT4X4 viewProj, invViewProj, view, proj;
    XMFLOAT3 cameraPos; float time;
    XMFLOAT3 cameraForward; float dt;
    XMFLOAT3 cameraRight; float fovY;
    XMFLOAT3 cameraUp; float aspect;
    XMFLOAT3 witchPos; float witchSpeed;
    XMFLOAT3 witchForward; float witchAltitudeAGL;
    XMFLOAT3 witchVel; float witchSkimFactor;
    XMFLOAT3 witchLanternPos; float witchLanternIntensity;
    XMFLOAT3 sunDir; float sunIntensity;
    XMFLOAT3 sunColor; float timeOfDay;
    XMFLOAT3 moonDir; float moonIntensity;
    XMFLOAT3 skyZenithColor; float starVisibility;
    XMFLOAT3 skyHorizonColor; float cloudCoverage;
    XMFLOAT3 fogColor; float fogDensity;
    XMFLOAT3 ambientSkyColor; float dxrEnabled;
    XMFLOAT3 ambientGroundColor; float windEnergy;
    XMFLOAT2 wakeCenterXZ; float wakeWorldSize; float wakeResetFlag;
    XMFLOAT2 screenSize; XMFLOAT2 invScreenSize;
    XMFLOAT4 hudParams;
    XMFLOAT4 lighthousePosAndGlow;
    XMFLOAT4 lighthouseBeamDirAndNightGlow;
    XMFLOAT4 windParams;
    XMFLOAT4 renderParams;
    XMFLOAT4 terrainAtlasMeta;   // x=(float)activeCenterRx, y=(float)activeCenterRz, z=RegionWorldSize (2560.0f), w=(float)RegionTileSize (512.0f)
    XMFLOAT4 terrainAtlasState;  // x=activeMinX, y=activeMinZ, z=activeSpan (7680.0f), w=(float)validSlotBitmask (bits 0..8 for slotZ*3+slotX, 0..511)
    XMFLOAT4X4 viewProjNoJitter;
    XMFLOAT4X4 invViewProjNoJitter;
    XMFLOAT4X4 prevViewProjNoJitter;
    XMFLOAT4 taaParams;          // x,y = jitter in NDC; z = historyValid (0/1); w = frameCounter
    XMFLOAT4 prevWitchPos;       // xyz = previous witch world pos; w = taaEnabled (0/1)
    XMFLOAT4 paletteShadowTint;  // rgb = cool shadow tint; w unused
    XMFLOAT4 paletteKey;         // rgb = key tint; w = key scale
    XMFLOAT4 paletteFill;        // rgb = fill tint; w = fill scale
    XMFLOAT4 paletteRim;         // rgb = rim tint; w = rim strength
    XMFLOAT4 gradeParams;        // x = exposure, y = contrast, z = saturation, w = vibrance
    XMFLOAT4 gradeLift;          // rgb = shadow lift tint, w = highlight desat strength
    XMFLOAT4 gradeMisc;          // x = vignette, y = sharpen, z = bloomStrength, w = godRayStrength
    XMFLOAT4 forestAtmos;        // x = interior, y = fogDensity, z = groundY, w = beamBoost
    XMFLOAT4 postOpticalA;       // auto exposure enabled, EV bias, bloom, halation
    XMFLOAT4 postOpticalB;       // flare, DoF, focus distance (m), aperture (full-res px)
    XMFLOAT4 postOpticalC;       // ink, HDR10 enabled, peak nits, paper white nits
    XMFLOAT4 postOpticalD;       // day, twilight, night, LUT blend
    XMFLOAT4 displayMetrics;     // Display dimensions and reciprocals
    XMFLOAT4 upscaleParams;      // Mip bias, shutter strength, previous wind spin and time
    XMFLOAT4 jitterParams;       // Current and previous jitter in render pixels
    XMFLOAT4 renderAllocMetrics; // Physical dimensions and active UV scale
    XMFLOAT4 witchHeadForward;   // xyz = live world head forward (+Z), w = 1.0 when 2D Face SDF active
    XMFLOAT4 witchHeadRight;     // xyz = live world head +UV_u axis (left cheek in RH -> -X in LH), w = unused
    XMFLOAT4 witchHeadUp;        // xyz = live world head up (+Y), w = unused
    XMFLOAT4 rtPhase3Params; // DDGI enabled, contact shadows enabled, clustered light count, DDGI intensity
    XMFLOAT4 ddgiOrigin0; // cascade origin and spacing (6 m)
    XMFLOAT4 ddgiOrigin1; // cascade origin and spacing (24 m)
    XMFLOAT4 ddgiOrigin2; // cascade origin and spacing (96 m)
    XMFLOAT4 ddgiScroll0; // toroidal scroll and reset flag
    XMFLOAT4 ddgiScroll1;
    XMFLOAT4 ddgiScroll2;
    XMFLOAT4 clusterParams; // near Z, far Z, logarithmic scale and bias
    XMFLOAT4 atmosPhase4Params; // physical atmosphere, froxel fog, cloud shadows, 3D clouds
    XMFLOAT4 cloudShadowOrigin; // snapped anchor xyz, half extent in meters
    XMFLOAT4 froxelParams; // near, far, logarithmic scale, bias
    XMFLOAT4 weatherParamsA; // wetness, rain, snow, storm darkness
    XMFLOAT4 weatherParamsB{0,0,12.f,1.35f}; // lightning, rainbow, ocean wind m/s, choppiness
    XMFLOAT4 weatherLightningPos{0,0,0,1}; // world position xyz, fog density multiplier
    XMFLOAT4 phase5Params{}, rvtOriginAndSpan{}, rvtGridParams{}, hizParams{};
    XMFLOAT4 raceInfo, nextGate, previousRight, previousForward;
    XMFLOAT4 pacePosition, paceRight, paceForward, lastPacePosition, lastPaceRight, lastPaceForward;
    XMFLOAT4 splitInfo; // signed seconds, available, relative bend, bearing preview
    XMFLOAT4 circuitInfo; // count, western route selected, live gates, previous bend in radians
    XMFLOAT4 gateOrigins[3], gateNormals[3];
    XMFLOAT4 approachOrigin; // previous gate and screenshot feedback (+success / -failure)
    XMFLOAT4 approachForward; // previous gate direction, w is shelter under bridges
    XMFLOAT4 marketInfo; // active emitters, light sources selected per view
    XMFLOAT4 steamOrigin[10], steamAxis[10], steamColor[10];
    XMFLOAT4 flightAssist; // view height, pitch and transient feedback
};

static_assert(offsetof(FrameConstants,marketInfo)==1792 && offsetof(FrameConstants,flightAssist)==2288);
static_assert(offsetof(FrameConstants,approachOrigin)==1760);
static_assert(alignof(FrameConstants) == 256 && sizeof(FrameConstants) == 2304);
static_assert(offsetof(FrameConstants, invViewProj) == 64);
static_assert(offsetof(FrameConstants, view) == 128);
static_assert(offsetof(FrameConstants, proj) == 192);
static_assert(offsetof(FrameConstants, cameraPos) == 256);
static_assert(offsetof(FrameConstants, cameraForward) == 272);
static_assert(offsetof(FrameConstants, cameraRight) == 288);
static_assert(offsetof(FrameConstants, cameraUp) == 304);
static_assert(offsetof(FrameConstants, witchPos) == 320);
static_assert(offsetof(FrameConstants, witchForward) == 336);
static_assert(offsetof(FrameConstants, witchVel) == 352);
static_assert(offsetof(FrameConstants, witchLanternPos) == 368);
static_assert(offsetof(FrameConstants, sunDir) == 384);
static_assert(offsetof(FrameConstants, sunColor) == 400);
static_assert(offsetof(FrameConstants, moonDir) == 416);
static_assert(offsetof(FrameConstants, skyZenithColor) == 432);
static_assert(offsetof(FrameConstants, skyHorizonColor) == 448);
static_assert(offsetof(FrameConstants, fogColor) == 464);
static_assert(offsetof(FrameConstants, ambientSkyColor) == 480);
static_assert(offsetof(FrameConstants, ambientGroundColor) == 496);
static_assert(offsetof(FrameConstants, wakeCenterXZ) == 512);
static_assert(offsetof(FrameConstants, screenSize) == 528);
static_assert(offsetof(FrameConstants, hudParams) == 544);
static_assert(offsetof(FrameConstants, renderParams) == 608);
static_assert(offsetof(FrameConstants, terrainAtlasMeta) == 624);
static_assert(offsetof(FrameConstants, terrainAtlasState) == 640);
static_assert(offsetof(FrameConstants, viewProjNoJitter) == 656);
static_assert(offsetof(FrameConstants, invViewProjNoJitter) == 720);
static_assert(offsetof(FrameConstants, prevViewProjNoJitter) == 784);
static_assert(offsetof(FrameConstants, taaParams) == 848);
static_assert(offsetof(FrameConstants, prevWitchPos) == 864);
static_assert(offsetof(FrameConstants, paletteShadowTint) == 880);
static_assert(offsetof(FrameConstants, paletteKey) == 896);
static_assert(offsetof(FrameConstants, paletteFill) == 912);
static_assert(offsetof(FrameConstants, paletteRim) == 928);
static_assert(offsetof(FrameConstants, gradeParams) == 944);
static_assert(offsetof(FrameConstants, gradeLift) == 960);
static_assert(offsetof(FrameConstants, gradeMisc) == 976);
static_assert(offsetof(FrameConstants, forestAtmos) == 992);
static_assert(offsetof(FrameConstants, postOpticalA) == 1008);
static_assert(offsetof(FrameConstants, postOpticalB) == 1024);
static_assert(offsetof(FrameConstants, postOpticalC) == 1040);
static_assert(offsetof(FrameConstants, postOpticalD) == 1056);
static_assert(offsetof(FrameConstants, displayMetrics) == 1072);
static_assert(offsetof(FrameConstants, upscaleParams) == 1088);
static_assert(offsetof(FrameConstants, jitterParams) == 1104);
static_assert(offsetof(FrameConstants, renderAllocMetrics) == 1120);
static_assert(offsetof(FrameConstants, witchHeadForward) == 1136);
static_assert(offsetof(FrameConstants, rtPhase3Params) == 1184);
static_assert(offsetof(FrameConstants, atmosPhase4Params) == 1312);
static_assert(offsetof(FrameConstants, phase5Params) == 1408);
static_assert(offsetof(FrameConstants, raceInfo) == 1472);
static_assert(offsetof(FrameConstants, pacePosition) == 1536 && offsetof(FrameConstants, splitInfo) == 1632);

inline void CheckHr(HRESULT hr, std::string_view operation) {
    if (FAILED(hr)) {
        throw std::runtime_error(std::format("{} failed (0x{:08X})", operation,
                                             static_cast<unsigned>(hr)));
    }
}

inline std::string Utf8(std::wstring_view value) {
    if (value.empty()) return {};
    const int length = static_cast<int>(value.size());
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), length, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), length, result.data(), size, nullptr, nullptr);
    return result;
}
}
