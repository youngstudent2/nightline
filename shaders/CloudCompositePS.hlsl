#include "Common/CloudResolve.hlsli"
#include "Common/Rainbow.hlsli"
#include "Common/MarketSteam.hlsli"
cbuffer CloudCompositePass : register(b1) { uint cloudSrv, depthSrv; }
float4 CompositePS(float4 pos : SV_Position) : SV_Target0 {
    Texture2D<float> sceneDepth = ResourceDescriptorHeap[19];
    float z = sceneDepth[int2(pos.xy)];
    float4 layer = ResolveCloudLayer(pos.xy,z,cloudSrv,depthSrv);
    if (z <= 0 && weatherParamsB.y > .01 && layer.a < .999) {
        // Sunlit droplets on the viewer's side of the distant cloud deck.
        float3 ray = normalize(FrustumVector(pos.xy*invScreenSize-taaParams.xy*float2(.5,-.5)));
        layer.rgb += RainbowRadiance(ray)*(.58*(1-layer.a));
    }
    return SteamAir(layer,pos.xy,z);
}
