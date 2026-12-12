#include "Common/CloudMarch.hlsli"
cbuffer CloudPass : register(b1) { uint prevCloudSrv, curCloudUav, prevDepthSrv, curDepthUav; }

[numthreads(8,8,1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    uint2 halfSize = (uint2(screenSize)+1)/2;
    if (any(id.xy >= halfSize)) return;
    uint2 tile = id.xy & ~15u;
    if (all(tile+16u <= halfSize)) id.xy = tile + ((id.xy & 7u)<<1u) + ((id.xy>>3u)&1u);
    uint2 p0 = id.xy*2, p1 = min(p0+1,uint2(screenSize)-1);
    Texture2D<float> depth = ResourceDescriptorHeap[19];
    // Reverse Z: the minimum of four hardware depths is the furthest surface.
    float z = min(min(depth[p0],depth[p1]),min(depth[uint2(p0.x,p1.y)],depth[uint2(p1.x,p0.y)]));
    float viewZ = OpticalViewDepth(z);
    float2 uv = (p0+1.0)*invScreenSize;
    float3 eyeRay = FrustumVector(uv - taaParams.xy * float2(0.5,-0.5));
    float3 ray = normalize(eyeRay);
    float maxTileDist = z<=0 ? 32000 : viewZ*length(eyeRay);
    RWTexture2D<float2> tileDepth = ResourceDescriptorHeap[curDepthUav];
    float surfaceDepth = z<=0 ? -1 : viewZ;
    RWTexture2D<float4> result = ResourceDescriptorHeap[curCloudUav];
    float2 span = CloudInterval(ray,maxTileDist);
    if (atmosPhase4Params.w < 0.5 || span.x >= maxTileDist || span.y <= span.x) {
        tileDepth[id.xy] = float2(surfaceDepth,0);
        result[id.xy] = float4(0,0,0,1);
        return;
    }

    Texture2D<float2> oldDepth = ResourceDescriptorHeap[prevDepthSrv];
    // Predict parallax at the visible cloud mass, including when the eye is inside the slab.
    float seedDistance = taaParams.z>0.5 ? oldDepth[id.xy].y : 0;
    float anchorDist = min(seedDistance>0 ? seedDistance : 32000,maxTileDist);
    float4 prev = mul(float4(cameraPos+ray*anchorDist,1),prevViewProjNoJitter);
    float expectedZ = mul(float4(cameraPos+ray*maxTileDist,1),prevViewProjNoJitter).w;
    float2 prevUv = prev.xy/max(prev.w,1e-5)*float2(0.5,-0.5)+0.5;
    float4 history = 0;
    float weights = 0, historyDistance = 0;
    bool nearCloud = seedDistance>0 && seedDistance<100;
    if (taaParams.z>0.5 && !nearCloud && prev.w>0 && all(prevUv>=0) && all(prevUv<=1)) {
        Texture2D<float4> oldCloud = ResourceDescriptorHeap[prevCloudSrv];
        float2 texel = (prevUv*screenSize+jitterParams.zw)*0.5-0.5;
        int2 base = int2(floor(texel));
        float2 f = frac(texel);
        [unroll] for (uint i=0; i<4; ++i) {
            int2 offset = int2(i&1,i>>1);
            int2 q = clamp(base+offset,0,int2(halfSize)-1);
            float2 previous = oldDepth[q];
            float prevDist = previous.x;
            bool valid = z<=0 ? prevDist<0 : prevDist>0 && abs(prevDist-expectedZ)<max(1,expectedZ*0.025);
            float2 w = lerp(1-f,f,float2(offset));
            bool sameLayer = seedDistance > 0 ? previous.y > 0 && abs(previous.y-seedDistance)<max(60,seedDistance*0.16)
                                              : previous.y == 0;
            if (valid && sameLayer) {
                float weight = w.x*w.y;
                history += oldCloud[q]*weight;
                historyDistance += previous.y*weight;
                weights += weight;
            }
        }
    }
    bool validHistory = weights > 0.75;
    history /= max(weights,1e-5);
    bool trace = !validHistory || all((id.xy&1)==kOffset[uint(taaParams.w)&3]);
    if (!trace) {
        result[id.xy] = history;
        tileDepth[id.xy] = float2(surfaceDepth,historyDistance/weights);
        return;
    }
    float layerDistance;
    float4 sampleCloud = TraceCloudLayer(ray,id.xy,maxTileDist,layerDistance);
    // Transparent sky has no finite parallax anchor. Never propagate one from a vanishing wisp.
    tileDepth[id.xy] = float2(surfaceDepth,sampleCloud.a<0.994 ? layerDistance : 0);
    validHistory = validHistory && abs(history.a-sampleCloud.a)<0.12;
    result[id.xy] = validHistory ? lerp(history,sampleCloud,0.42) : sampleCloud;
}
