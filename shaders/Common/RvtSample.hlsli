#ifndef WW_RVT_SAMPLE
#define WW_RVT_SAMPLE
float SampleRvtTerrain(float2 xz, out float3 albedo, out float3 normal, out float roughness,
                       out float blendMask, out float surfaceMask) {
    albedo=0; normal=float3(0,1,0); roughness=.8; blendMask=0; surfaceMask=0;
    float halfSpan=rvtOriginAndSpan.w*.5;
    float2 edge = halfSpan-abs(xz-rvtOriginAndSpan.xz);
    float weight=smoothstep(0,18,min(edge.x,edge.y));
    [branch] if (phase5Params.z<=.5 || weight<=.001) return 0;
    float2 page=xz/rvtGridParams.y;
    Texture2D<uint2> table=ResourceDescriptorHeap[274];
    uint2 tile=table.Load(int3(int2(floor(page)) & 15,0));
    if ((tile.y & 0x8000u)==0) return 0;
    tile.y &= 0x7fffu;
    float2 uv=(tile*rvtGridParams.z+rvtGridParams.w+
               frac(page)*(rvtGridParams.z-2*rvtGridParams.w))/(rvtGridParams.x*rvtGridParams.z);
    Texture2D<float4> colors=ResourceDescriptorHeap[276], surfaces=ResourceDescriptorHeap[278];
    float4 color=colors.SampleLevel(linearClamp,uv,0), surface=surfaces.SampleLevel(linearClamp,uv,0);
    albedo=color.rgb; blendMask=color.a; roughness=surface.z; surfaceMask=surface.w;
    normal=float3(surface.x,sqrt(saturate(1-dot(surface.xy,surface.xy))),surface.y);
    return weight;
}
float SampleRvtTerrain(float2 xz,out float3 albedo,out float3 normal,out float roughness,out float blendMask) {
    float surfaceMask;
    return SampleRvtTerrain(xz,albedo,normal,roughness,blendMask,surfaceMask);
}
#endif
