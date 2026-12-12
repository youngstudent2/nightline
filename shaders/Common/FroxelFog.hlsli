#ifndef WW_FROXEL_FOG
#define WW_FROXEL_FOG
#include "Common/AtmosphereMapping.hlsli"

float FroxelSlice(float viewZ) { return clamp(log(max(viewZ,froxelParams.x))*froxelParams.z + froxelParams.w,0,63); }
float FroxelDepth(float slice) { return exp((slice-froxelParams.w)/froxelParams.z); }
float4 SampleFroxelFog(float3 p) {
    Texture3D<float4> fog = ResourceDescriptorHeap[218];
    SamplerState clampVolume = SamplerDescriptorHeap[0];
    float z = dot(p-cameraPos,cameraForward);
    float4 f = fog.SampleLevel(clampVolume,float3(VolumeScreenUv(p),(FroxelSlice(z)+0.5)/64),0);
    return lerp(float4(0,0,0,1),f,saturate(z/froxelParams.x));
}
float4 SampleFroxelFogSky(float2 uv) {
    Texture3D<float4> fog = ResourceDescriptorHeap[218];
    SamplerState clampVolume = SamplerDescriptorHeap[0];
    return fog.SampleLevel(clampVolume,float3(uv,63.5/64),0);
}
float3 ApplyFroxelFog(float3 color, float3 worldPos) {
    if (atmosPhase4Params.y <= 0.5) return color;
    float4 f = SampleFroxelFog(worldPos);
    return color * f.a + f.rgb;
}
#endif
