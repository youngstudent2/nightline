#include "../Common/SharedCB.hlsli"

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(screenSize))) return;
    RWTexture2D<float2> velocity = ResourceDescriptorHeap[125];
    if (velocity[id.xy].x > -50) return;
    Texture2D<float> depth = ResourceDescriptorHeap[19];
    velocity[id.xy] = CameraMotion(id.xy, depth.Load(int3(id.xy, 0)));
}
