#include "Common/Noise.hlsli"

// All frequencies divide the volume exactly. Wrapping the lattice keys also
// makes interpolation across the hardware wrap boundary continuous.
float3 Feature(int3 cell, uint period) {
    uint3 q = uint3(cell) & (period-1);
    uint key = q.x*0x9e3779b9u + q.y*0x85ebca6bu + q.z*0xc2b2ae35u;
    return float3(HashBits(key+uint4(13,367,1151,0)).xyz >> 8) / 16777216.0;
}
float Worley(float3 uv, uint period) {
    float3 p = uv*period;
    int3 base = int3(floor(p));
    float3 f = frac(p);
    float d2 = 2;
    [loop] for (int z=-1; z<=1; ++z)
        [unroll] for (int y=-1; y<=1; ++y)
            [unroll] for (int x=-1; x<=1; ++x) {
                int3 off = int3(x,y,z);
                float3 d = off + Feature(base+off,period) - f;
                d2 = min(d2,dot(d,d));
            }
    return saturate(1-sqrt(d2));
}
float Perlin(float3 uv, uint period) {
    float3 p = uv*period, f = frac(p);
    float3 fade = f*f*f*(f*(f*6-15)+10);
    float n = 0;
    [unroll] for (uint i=0; i<8; ++i) {
        int3 corner = int3(i&1,(i>>1)&1,i>>2);
        float3 weight = lerp(1-fade,fade,float3(corner));
        float3 grad = normalize(Feature(int3(floor(p))+corner,period)*2-1+1e-5);
        n += dot(grad,f-corner)*weight.x*weight.y*weight.z;
    }
    return saturate(0.5+n);
}
[numthreads(4,4,4)]
void ShapeNoiseCS(uint3 id : SV_DispatchThreadID) {
    float3 uv = (id+0.5)/128;
    float4 w = float4(Worley(uv,4),Worley(uv,8),Worley(uv,16),Worley(uv,32));
    float perlin = Perlin(uv,4)*0.7 + Perlin(uv,8)*0.3;
    float3 fbm = w.xyz*0.68 + w.yzw*0.32;
    RWTexture3D<float4> result = ResourceDescriptorHeap[209];
    result[id] = float4(lerp(fbm.x,1,perlin),fbm);
}
[numthreads(4,4,4)]
void DetailNoiseCS(uint3 id : SV_DispatchThreadID) {
    float3 uv = (id+0.5)/32;
    RWTexture3D<float4> result = ResourceDescriptorHeap[211];
    result[id] = float4(Worley(uv,2),Worley(uv,4),Worley(uv,8),1);
}
