#ifndef WW_SHARED_CB
#define WW_SHARED_CB

cbuffer FrameCB : register(b0) {
    row_major float4x4 viewProj;
    row_major float4x4 invViewProj;
    row_major float4x4 view;
    row_major float4x4 proj;
    float3 cameraPos; float time;
    float3 cameraForward; float dt;
    float3 cameraRight; float fovY;
    float3 cameraUp; float aspect;
    float3 witchPos; float witchSpeed;
    float3 witchForward; float witchAltitudeAGL;
    float3 witchVel; float witchSkimFactor;
    float3 witchLanternPos; float witchLanternIntensity;
    float3 sunDir; float sunIntensity;
    float3 sunColor; float timeOfDay;
    float3 moonDir; float moonIntensity;
    float3 skyZenithColor; float starVisibility;
    float3 skyHorizonColor; float cloudCoverage;
    float3 fogColor; float fogDensity;
    float3 ambientSkyColor; float dxrEnabled;
    float3 ambientGroundColor; float windEnergy;
    float2 wakeCenterXZ; float wakeWorldSize; float wakeResetFlag;
    float2 screenSize; float2 invScreenSize;
    float4 hudParams;
    float4 lighthousePosAndGlow;
    float4 lighthouseBeamDirAndNightGlow;
    float4 windParams;
    float4 renderParams;
    float4 terrainAtlasMeta;   // x=activeCenterRx, y=activeCenterRz, z=RegionWorldSize (2560.0), w=RegionTileSize (512.0)
    float4 terrainAtlasState;  // x=activeMinX, y=activeMinZ, z=activeSpan (7680.0), w=validSlotBitmask (bits 0..8 for slotZ*3+slotX, 0..511)
    row_major float4x4 viewProjNoJitter;
    row_major float4x4 invViewProjNoJitter;
    row_major float4x4 prevViewProjNoJitter;
    float4 taaParams;
    float4 prevWitchPos;
    float4 paletteShadowTint;
    float4 paletteKey;
    float4 paletteFill;
    float4 paletteRim;
    float4 gradeParams;
    float4 gradeLift;
    float4 gradeMisc;
    float4 forestAtmos;
    float4 postOpticalA, postOpticalB, postOpticalC, postOpticalD;
    float4 displayMetrics, upscaleParams, jitterParams, renderAllocMetrics;
    float4 witchHeadForward, witchHeadRight, witchHeadUp;
    float4 rtPhase3Params;
    float4 ddgiOrigin0;
    float4 ddgiOrigin1;
    float4 ddgiOrigin2;
    float4 ddgiScroll0;
    float4 ddgiScroll1;
    float4 ddgiScroll2;
    float4 clusterParams;
    float4 atmosPhase4Params;
    float4 cloudShadowOrigin;
    float4 froxelParams;
    float4 weatherParamsA;
    float4 weatherParamsB;
    float4 weatherLightningPos;
    float4 phase5Params, rvtOriginAndSpan, rvtGridParams, hizParams;
    float4 raceInfo, nextGate, previousRight, previousForward;
    float4 pacePosition, paceRight, paceForward, lastPacePosition, lastPaceRight, lastPaceForward;
    float4 splitInfo;
    float4 circuitInfo, gateOrigins[3], gateNormals[3];
    float4 approachOrigin, approachForward;
    float4 marketInfo, steamOrigin[10], steamAxis[10], steamColor[10];
    float4 flightAssist;
};

// Motion is unjittered previous UV minus current UV. Behind-camera projections have no history.
float2 ClipMotion(float4 curr, float4 prev) {
    if (taaParams.z < 0.5 || min(curr.w, prev.w) <= 1e-5) return 0;
    float2 v = (prev.xy / prev.w - curr.xy / curr.w) * float2(0.5, -0.5);
    return all(isfinite(v)) ? clamp(v, -1.0, 1.0) : 0;
}
float2 ComputeMotionVector(float3 world, float3 prevWorld) {
    return ClipMotion(mul(float4(world, 1), viewProjNoJitter), mul(float4(prevWorld, 1), prevViewProjNoJitter));
}
float2 CameraMotion(float2 pixel, float z) {
    if (taaParams.z < 0.5) return 0;
    float2 ndc = (pixel + 0.5) * invScreenSize * float2(2, -2) + float2(-1, 1) - taaParams.xy;
    float4 homogeneous = mul(float4(ndc, z > 0 ? z : 0.0001, 1), invViewProjNoJitter);
    if (abs(homogeneous.w) < 1e-9) return 0;
    float3 world = homogeneous.xyz / homogeneous.w;
    float4 previous = z > 0 ? mul(float4(world, 1), prevViewProjNoJitter)
                            : mul(float4(normalize(world - cameraPos), 0), prevViewProjNoJitter);
    return ClipMotion(float4(ndc, z, 1), previous);
}
int2 RenderPixel(float2 uv) { return clamp(int2(uv * screenSize), 0, int2(screenSize) - 1); }

// Linear sampling must clamp at the active subrectangle's texel centers, including odd edge tiles.
float2 RenderTextureUv(float2 uv, uint divisor) {
    if (divisor == 1) return clamp(uv, 0.5 * invScreenSize, 1 - 0.5 * invScreenSize) * renderAllocMetrics.zw;
    float2 active = ceil(screenSize / divisor);
    float2 allocated = ceil(renderAllocMetrics.xy / divisor);
    return clamp(uv * active, 0.5, active - 0.5) / allocated;
}
struct VelocityOutput {
    float4 color : SV_Target0;
    float2 velocity : SV_Target1;
};
struct WaterDepthOutput {
    float4 normalClass : SV_Target0;
    float2 velocity : SV_Target1;
    float reactive : SV_Target2;
    float witchMask : SV_Target3;
};
struct ReactiveOutput {
    float4 color : SV_Target0;
    float reactive : SV_Target1;
};
ReactiveOutput WithReactive(float4 color, float coverage) {
    ReactiveOutput result = {color, saturate(coverage * 1.25)};
    return result;
}

float OpticalViewDepth(float z) {
    return z <= 0 ? 32000.0 : proj[3][2] / max(1e-6, z - proj[2][2]);
}

float OpticalCoc(float depth) {
    float focus = postOpticalB.z;
    float delta = depth - focus;
    float deadzone = max(1.1, focus * 0.22);
    float radius = postOpticalB.w * 0.5;
    if (delta >= 0) return radius * saturate((delta - deadzone) / max(depth, 1.0));
    return -0.65 * radius * saturate((-delta - deadzone) / max(depth, 1.0));
}

#endif
