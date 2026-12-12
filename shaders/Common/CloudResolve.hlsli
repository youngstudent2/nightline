#ifndef WW_CLOUD_RESOLVE
#define WW_CLOUD_RESOLVE
#include "Common/CloudMarch.hlsli"
float4 ResolveCloudLayer(float2 pos, float z, uint cloudSrv, uint depthSrv) {
    Texture2D<float4> clouds = ResourceDescriptorHeap[cloudSrv];
    Texture2D<float2> tileDepth = ResourceDescriptorHeap[depthSrv];
    float viewZ = OpticalViewDepth(z);
    float2 pixel = pos.xy*0.5-0.5;
    int2 size = (int2(screenSize)+1)/2;
    float4 sum = 0;
    float2 f = frac(pixel);
    float weights = 0;
    [unroll] for (uint i=0; i<4; ++i) {
        int2 offset = int2(i&1,i>>1);
        int2 q = clamp(int2(floor(pixel))+offset,0,size-1);
        float d = tileDepth[q].x;
        bool valid = z<=0 ? d<0 : d>0 && abs(d-viewZ)<max(1,viewZ*0.035);
        if (valid) {
            float2 w = lerp(1-f,f,float2(offset));
            sum += clouds[q]*w.x*w.y;
            weights += w.x*w.y;
        }
    }
    if (weights>0.001) return sum/weights;
    // Thin silhouettes can have no representative half-resolution tile.
    float3 v = FrustumVector(pos.xy*invScreenSize-taaParams.xy*float2(0.5,-0.5));
    float limit = z<=0 ? 32000 : viewZ*length(v);
    float layerDistance;
    return TraceCloudLayer(normalize(v),pos.xy,limit,layerDistance);
}
#endif
