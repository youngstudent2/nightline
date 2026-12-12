#ifndef WW_RAY_SCREEN
#define WW_RAY_SCREEN
#include "Common/SharedCB.hlsli"

float InterleavedNoise(float2 pixel) {
    return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
}

static const uint2 kOffset[4] = {uint2(0, 0), uint2(1, 1), uint2(1, 0), uint2(0, 1)};
// A finite FP16 sky sentinel keeps bilinear history sampling well-defined.
static const float SkyDepth = 65504.0;

uint2 TracePixel(uint2 halfPixel) {
    return min(halfPixel * 2u + kOffset[uint(taaParams.w) & 3u], uint2(screenSize) - 1u);
}

float3 ReconstructWorld(uint2 pixel, float z) {
    const float2 ndc = (float2(pixel) + 0.5) * invScreenSize * float2(2, -2) + float2(-1, 1);
    // Evaluate the jittered inverse projection relative to the eye. Homogeneous world-space
    // division subtracts large terms on distant continents, moving shadow rays inside trunks.
    const float2 xy = ndc - taaParams.xy;
    const float3 ray = cameraForward + xy.x * invViewProj[0].xyz + xy.y * invViewProj[1].xyz;
    const float viewZ = proj[3][2] / max(1e-6, z - proj[2][2]);
    return cameraPos + ray * viewZ;
}

#endif
