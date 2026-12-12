#ifndef WW_WORLD_FIELD
#define WW_WORLD_FIELD

#include "Common/SharedCB.hlsli"

struct WorldSample {
    float height;
    float plainsWeight, forestWeight, coastWeight, oceanWeight;
    float meadowFlowerDensity;
};

float blend(float a, float b, float t) { return a + (b - a) * t; }

float ramp(float a, float b, float x) {
    const float t = saturate((x - a) / (b - a));
    return t * t * (3.0 - 2.0 * t);
}

// Analytic twin of src/world/IslandField.h.
float IslandCanalHalfWidth(float z) { return 43.0; }

float SampleIslandHeight(float2 xz) {
    const float coast = 1536.0 - max(abs(xz.x), abs(xz.y));
    const float quay = max(abs(xz.x) - IslandCanalHalfWidth(xz.y), xz.y - 210.0);
    return blend(-18.0, 4.5, ramp(-2.0, 2.0, min(coast, quay)));
}

float SampleTerrainHeight(float2 xz) {
    return SampleIslandHeight(xz);
}

float SampleTerrainHeightLinear(float2 xz, SamplerState samp) {
    return SampleIslandHeight(xz);
}

float3 SampleTerrainNormalStep(float2 xz, float stepMeters) {
    const float hL = SampleIslandHeight(xz - float2(stepMeters, 0.0));
    const float hR = SampleIslandHeight(xz + float2(stepMeters, 0.0));
    const float hD = SampleIslandHeight(xz - float2(0.0, stepMeters));
    const float hU = SampleIslandHeight(xz + float2(0.0, stepMeters));
    return normalize(float3(hL - hR, 2.0 * stepMeters, hD - hU));
}

float3 SampleTerrainNormal(float2 xz) {
    return SampleTerrainNormalStep(xz, 1.5);
}

float3 SampleTerrainNormalLinearStep(float2 xz, float stepMeters, SamplerState samp) {
    return SampleTerrainNormalStep(xz, stepMeters);
}

float3 SampleTerrainNormalLinear(float2 xz, SamplerState samp) {
    return SampleTerrainNormalStep(xz, 1.5);
}

WorldSample SampleWorld(float2 xz) {
    const float h = SampleIslandHeight(xz);
    const float ocean = 1.0 - ramp(-2.5, 1.5, h);
    const float land = 1.0 - ocean;
    WorldSample s;
    s.height = h;
    s.plainsWeight = land;
    s.forestWeight = 0.0;
    s.coastWeight = ocean * 0.25;
    s.oceanWeight = ocean;
    s.meadowFlowerDensity = 0.0;
    return s;
}

float CountryPathMask(float2 xz) {
    return 0.0;
}

#endif
