#include "Common/WeatherParticle.hlsli"
#include "Common/Noise.hlsli"
cbuffer WeatherPass : register(b1) { uint initialize; }

[numthreads(128,1,1)]
void CSMain(uint id : SV_DispatchThreadID) {
    RWStructuredBuffer<float4> particles = ResourceDescriptorHeap[235];
    const float3 box = float3(64,40,64);
    float4 p;
    if (initialize) {
        float4 random = (HashBits(id*4+uint4(0,1,2,3)) >> 8)/16777216.;
        p = float4(cameraPos+(random.xyz-.5)*box,random.w);
    } else {
        p = particles[id];
    }
    bool snow = frac(p.w*57.17) < SnowFraction();
    p.xyz += PrecipitationVelocity(p.w,snow)*dt;
    p.xyz = frac((p.xyz-cameraPos+box*.5)/box)*box-box*.5+cameraPos;
    particles[id] = p;
}
