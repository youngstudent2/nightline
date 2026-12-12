#define WW_RAY_LIGHTING_ONLY
#include "Compute/GodRaysCS.hlsl"
#include "Common/DdgiSample.hlsli"
#include "Common/RtCityHit.hlsli"

cbuffer DdgiPass : register(b1) {
    uint cascade;
    int3 scrollDelta;
    uint resetAtlas;
};
int3 LogicalProbe(uint id) { return int3(id & 15u, id >> 8, (id >> 4) & 15u); }

float3 ProbeRay(uint ray) {
    const float goldenAngle = 2.39996323;
    float y = 1 - (ray + 0.5) / 16;
    float s,c;
    sincos(goldenAngle * ray,s,c);
    float r = sqrt(1-y*y);
    float3 dir = float3(r*c,y,r*s);
    // Rotate the entire Fibonacci lattice, including its polar axis.
    float a,b;
    sincos(taaParams.w * goldenAngle,a,b);
    dir.xy = float2(b*dir.x-a*dir.y,a*dir.x+b*dir.y);
    sincos(taaParams.w * 1.32471796,a,b);
    dir.xz = float2(b*dir.x-a*dir.z,a*dir.x+b*dir.z);
    return dir;
}

[numthreads(32,2,1)]
void TraceCS(uint3 id : SV_DispatchThreadID) {
    // The trace CB describes last frame's atlases. Only the ray origin moves.
    float4 previous = DdgiOrigin(cascade);
    float3 pos = previous.xyz + (LogicalProbe(id.y) + scrollDelta) * previous.w;
    float3 dir = ProbeRay(id.x);
    RayDesc ray = {pos, 0.04, dir, min(900.0, previous.w * 12)};
    RaytracingAccelerationStructure tlas = ResourceDescriptorHeap[SceneTlasSlot];
    WW_RAY_QUERY(RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES) q;
    q.TraceRayInline(tlas, RAY_FLAG_FORCE_OPAQUE, RtMaskProps, ray);
    q.Proceed();
    RWTexture2D<float4> rays = ResourceDescriptorHeap[171];
    if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) {
        float3 sky = lerp(skyHorizonColor, skyZenithColor, saturate(dir.y));
        sky += sunColor * sunIntensity * pow(saturate(dot(dir, sunDir)), 24) * 0.45;
        rays[id.xy] = float4(min(sky, 6.0), ray.TMax);
        return;
    }
    float t = q.CommittedRayT();
    float3 hit = pos + dir * t;
    StructuredBuffer<RtLightInstanceMeta> metadata = ResourceDescriptorHeap[SceneInstanceMetaSlot];
    RtLightInstanceMeta instance = metadata[q.CommittedInstanceID()];
    uint kind = uint(instance.params.z);
    if (kind >= RtWitchKind) {
        rays[id.xy] = float4(ambientSkyColor * 0.5, t);
        return;
    }
    float3 hitN;
    float hitR;
    const float3 lit = ShadeCityRtHit(kind, q.CommittedPrimitiveIndex(), q.CommittedTriangleBarycentrics(),
                                      hit, dir, (float3x4)q.CommittedWorldToObject3x4(),
                                      instance.baseColor, t, true, true, hitN, hitR);
    if (dot(hitN, dir) > 0) {
        rays[id.xy] = float4(0, 0, 0, -t * 0.25);
        return;
    }
    rays[id.xy] = float4(min(14.0, lit), t);
}

groupshared float4 gsRays[32];
groupshared float3 gsDir[32];
void LoadProbeRays(uint probe, uint lane) {
    if (lane < 32) {
        Texture2D<float4> rays = ResourceDescriptorHeap[170];
        gsRays[lane] = rays.Load(int3(lane,probe,0));
        gsDir[lane] = ProbeRay(lane);
    }
    GroupMemoryBarrierWithGroupSync();
}
bool ReplaceHistory(int3 p) {
    int3 old = p + scrollDelta;
    return resetAtlas || any(old < 0) || any(old > int3(15,7,15));
}

[numthreads(8,8,1)]
void BlendIrradianceCS(uint3 g : SV_GroupID, uint3 xy : SV_GroupThreadID, uint lane : SV_GroupIndex) {
    LoadProbeRays(g.x,lane);
    float3 dir = OctDecode((xy.xy+0.5)/8*2-1);
    float3 sum = 0;
    float weights = 0;
    uint backfaces = 0;
    [unroll] for (uint i=0; i<32; ++i) {
        float4 ray = gsRays[i];
        backfaces += ray.w < 0;
        float w = ray.w > 0 ? saturate(dot(dir,gsDir[i])) : 0;
        sum += w*ray.rgb;
        weights += w;
    }
    int3 p = LogicalProbe(g.x);
    uint2 pixel = DdgiTile(p,int3(DdgiScroll(cascade).xyz))*10 + 1 + xy.xy;
    RWTexture2D<float4> atlas = ResourceDescriptorHeap[173+cascade*2];
    float4 next = backfaces > 8 ? 0 : float4(pow(max(0,sum/max(weights,1e-5)),1/2.2),1);
    if (!ReplaceHistory(p)) next = lerp(atlas[pixel],next,0.08);
    atlas[pixel] = next;
}

[numthreads(14,14,1)]
void BlendDistanceCS(uint3 g : SV_GroupID, uint3 xy : SV_GroupThreadID, uint lane : SV_GroupIndex) {
    LoadProbeRays(g.x,lane);
    float3 dir = OctDecode((xy.xy+0.5)/14*2-1);
    float limit = DdgiOrigin(cascade).w*1.5;
    float2 sum = 0;
    float weights = 0;
    [unroll] for (uint i=0; i<32; ++i) {
        float w = pow(saturate(dot(dir,gsDir[i])),64);
        float d = min(abs(gsRays[i].w),limit);
        sum += w * float2(d,d*d);
        weights += w;
    }
    int3 p = LogicalProbe(g.x);
    uint2 pixel = DdgiTile(p,int3(DdgiScroll(cascade).xyz))*16 + 1 + xy.xy;
    RWTexture2D<float2> atlas = ResourceDescriptorHeap[179+cascade*2];
    float2 next = sum/max(weights,1e-12);
    if (!ReplaceHistory(p)) next = lerp(atlas[pixel],next,0.08);
    atlas[pixel] = next;
}

// Adjacent octahedral edge texels mirror along each side. Corners wrap diagonally.
void BorderTexels(uint lane, uint n, out uint2 dst, out uint2 src) {
    uint side = lane / n, j = lane % n;
    if (side == 0)      { dst = uint2(0,j+1);   src = uint2(1,n-j); }
    else if (side == 1) { dst = uint2(n+1,j+1); src = uint2(n,n-j); }
    else if (side == 2) { dst = uint2(j+1,0);   src = uint2(n-j,1); }
    else if (side == 3) { dst = uint2(j+1,n+1); src = uint2(n-j,n); }
    else {
        uint2 corner = uint2(j & 1, j >> 1);
        dst = corner*(n+1);
        src = n-corner*(n-1);
    }
}
[numthreads(64,1,1)]
void CopyBorderCS(uint3 g : SV_GroupID, uint lane : SV_GroupIndex) {
    uint2 tile = DdgiTile(LogicalProbe(g.x),int3(DdgiScroll(cascade).xyz));
    uint2 dst,src;
    if (lane < 36) {
        BorderTexels(lane,8,dst,src);
        RWTexture2D<float4> atlas = ResourceDescriptorHeap[173+2*cascade];
        atlas[tile*10 + dst] = atlas[tile*10 + src];
    }
    if (lane < 60) {
        BorderTexels(lane,14,dst,src);
        RWTexture2D<float2> atlas = ResourceDescriptorHeap[179+2*cascade];
        atlas[tile*16 + dst] = atlas[tile*16 + src];
    }
}
