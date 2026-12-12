#include "Common/ClusterLights.hlsli"

// One group per depth slice. All 144 screen tiles reuse each view-space transform.
groupshared float4 spheres[144];
groupshared uint candidates[5];
[numthreads(16,9,1)]
void CSMain(uint3 group : SV_GroupID, uint3 tile : SV_GroupThreadID, uint lane : SV_GroupIndex) {
    uint slice = group.z;
    float z0 = clusterParams.x * exp(slice / clusterParams.z);
    float z1 = clusterParams.x * exp((slice+1) / clusterParams.z);
    float2 scale = 1 / float2(proj[0][0],proj[1][1]);
    float2 lo = (float2(tile.x,8-tile.y)/float2(16,9)*2-1)*scale;
    float2 hi = lo + 2*scale/float2(16,9);
    float3 lower = float3(min(lo*z0,lo*z1),z0);
    float3 upper = float3(max(hi*z0,hi*z1),z1);
    uint base = 32*(tile.x + 16*(tile.y + 9*slice));
    uint count = 0;
    StructuredBuffer<SceneLight> lights = ResourceDescriptorHeap[188];
    RWStructuredBuffer<uint2> grid = ResourceDescriptorHeap[190];
    RWStructuredBuffer<uint> indices = ResourceDescriptorHeap[192];
    uint lightCount = uint(rtPhase3Params.z);
    for (uint first = 0; first < lightCount; first += 144) {
        if (lane < 5) candidates[lane] = 0;
        GroupMemoryBarrierWithGroupSync();
        if (first + lane < lightCount) {
            SceneLight light = lights[first + lane];
            float3 center = mul(float4(light.position,1),view).xyz;
            spheres[lane] = float4(center,light.radius);
            if (SceneLightTimeWeight(light.params.x) >= 0.01 &&
                center.z + light.radius >= z0 && center.z - light.radius <= z1 &&
                all(abs(center.xy) <= scale*z1 + light.radius)) {
                InterlockedOr(candidates[lane >> 5],1u << (lane & 31));
            }
        }
        GroupMemoryBarrierWithGroupSync();
        for (uint word = 0; word < 5 && count < 32; ++word) {
            uint mask = candidates[word];
            while (mask && count < 32) {
                uint j = word*32 + firstbitlow(mask);
                mask &= mask-1;
                float4 sphere = spheres[j];
                float3 delta = sphere.xyz - clamp(sphere.xyz,lower,upper);
                if (dot(delta,delta) <= sphere.w*sphere.w) indices[base + count++] = first+j;
            }
        }
        GroupMemoryBarrierWithGroupSync();
    }
    grid[base/32] = uint2(base,count);
}
