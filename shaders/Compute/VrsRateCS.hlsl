#include "../Common/SharedCB.hlsli"
cbuffer RatePass : register(b1) { uint prevColorSlot, tileSize, hasPrevColor; }
SamplerState linearClamp : register(s0);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy * tileSize >= uint2(screenSize))) return;
    RWTexture2D<uint> rate = ResourceDescriptorHeap[135];
    if (!hasPrevColor) { rate[id.xy] = 0; return; }
    Texture2D<float4> previous = ResourceDescriptorHeap[prevColorSlot];
    Texture2D<float2> velocity = ResourceDescriptorHeap[60];
    Texture2D<float> depth = ResourceDescriptorHeap[19], witch = ResourceDescriptorHeap[124];
    float minZ = 32000, maxZ = 0, speed = 0;
    float gradX = 0, gradY = 0, above[4] = {0,0,0,0};
    [unroll] for (uint y = 0; y < 4; ++y) {
        float left = 0;
        [unroll] for (uint x = 0; x < 4; ++x) {
            uint2 px = min(id.xy * tileSize + (uint2(x,y)*2+1) * tileSize / 8, uint2(screenSize)-1);
            if (witch.Load(int3(px,0)) > 0.25) { rate[id.xy] = 0; return; }
            float raw = depth.Load(int3(px,0)), z = OpticalViewDepth(raw);
            minZ = min(minZ,z);
            maxZ = max(maxZ,z);
            float2 v = velocity.Load(int3(px,0));
            if (v.x < -50) v = CameraMotion(px, raw);
            float2 uv = (px + 0.5 - jitterParams.xy) * invScreenSize + v;
            if (any(uv < 0) || any(uv > 1)) { rate[id.xy] = 0; return; }
            float3 rgb = previous.SampleLevel(linearClamp, uv, 0).rgb;
            float luma = log2(1 + max(0, dot(rgb, float3(0.2126,0.7152,0.0722))));
            if (x) gradX = max(gradX, abs(luma-left));
            if (y) gradY = max(gradY, abs(luma-above[x]));
            above[x] = left = luma;
            speed = max(speed,length(v*displayMetrics.xy));
        }
    }
    uint result = 0;
    if (maxZ - minZ <= max(0.5, minZ*0.04) && max(gradX,gradY) <= 0.10) {
        if (max(gradX,gradY) < 0.035 && (minZ > 60 || speed > 6)) result = 5;
        else if (gradX < 0.04 && gradY >= 0.05) result = 4;
        else if (gradY < 0.04 && gradX >= 0.05) result = 1;
    }
    rate[id.xy] = result;
}
