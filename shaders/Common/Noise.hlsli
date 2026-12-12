#ifndef WW_NOISE
#define WW_NOISE

uint4 HashBits(uint4 n) {
    n = (n ^ (n >> 16)) * 0x7feb352du;
    n = (n ^ (n >> 15)) * 0x846ca68bu;
    return n ^ (n >> 16);
}

float3 Hash23(float2 p) {
    const uint2 cell = asuint(int2(p));
    const uint seed = cell.x * 0x9e3779b9u + cell.y;
    return float3(HashBits(seed + uint4(0u, 17431u, 41047u, 0u)).xyz >> 8) / 16777216.0;
}

float Noise3(float3 p) {
    const float3 f = frac(p);
    const float3 u = f * f * (3.0 - 2.0 * f);
    const uint3 cell = asuint(int3(floor(p)));
    const uint index = cell.x + cell.y * 0x9e3779b9u + cell.z * 0x85ebca6bu;
    const uint4 corners = uint4(0u, 1u, 0x9e3779b9u, 0x9e3779bau);
    const float4 a = float4(HashBits(index + corners) >> 8) / 16777216.0;
    const float4 b = float4(HashBits(index + corners + 0x85ebca6bu) >> 8) / 16777216.0;
    const float4 c = lerp(a, b, u.z);
    return lerp(lerp(c.x, c.y, u.x), lerp(c.z, c.w, u.x), u.y);
}

float Fbm2(float3 p) {
    const float a = Noise3(p);
    p = p * 2.04 + float3(11.7, 5.4, -7.2);
    const float b = Noise3(p);
    return (a * 2.0 + b) * (1.0 / 3.0);
}

float Fbm3(float3 p) {
    const float a = Noise3(p);
    p = p * 2.03 + float3(11.7, 5.4, -7.2);
    const float b = Noise3(p);
    p = p * 2.07 + float3(-4.1, 8.4, 3.8);
    const float c = Noise3(p);
    return (a * 4.0 + b * 2.0 + c) / 7.0;
}

#ifndef WW_LINEAR_WRAP_DECLARED
#define WW_LINEAR_WRAP_DECLARED
SamplerState linearWrap : register(s2);
#endif

float FastNoise2D(float2 p) {
    Texture2D<float4> lut = ResourceDescriptorHeap[81];
    return lut.SampleLevel(linearWrap, p * (1.0 / 16.0), 0.0).r;
}
float FastFbm2D(float2 p) {
    Texture2D<float4> lut = ResourceDescriptorHeap[81];
    return lut.SampleLevel(linearWrap, p * (1.0 / 16.0), 0.0).g;
}
float2 FastFbm2Grad(float2 p) {
    Texture2D<float4> lut = ResourceDescriptorHeap[81];
    return (lut.SampleLevel(linearWrap, p * (1.0 / 16.0), 0.0).ba - 0.5) * 4.0;
}
float2 NoisePlaneXY(float3 p) {
    return float2(p.y, -p.x) * 1.03 - p.z * float2(0.57, 0.82) + float2(7.1, 3.9);
}
float FastNoise3D(float3 p) {
    return lerp(FastNoise2D(p.xz + p.y * float2(0.73, 0.41)), FastNoise2D(NoisePlaneXY(p)), 0.4);
}
float FastFbm3D(float3 p) {
    return lerp(FastFbm2D(p.xz + p.y * float2(0.73, 0.41)), FastFbm2D(NoisePlaneXY(p)), 0.4);
}

float3 FastTerrainBumpNormal(float3 n, float3 p, float strength) {
    if (strength <= 0.001) return n;
    const float2 g = FastFbm2Grad(p.xz * 0.36) * 0.36;
    const float3 grad = float3(g.x, 0.0, g.y);
    return normalize(n - (grad - n * dot(grad, n)) * strength);
}
float3 FastPerturbNormal(float3 n, float3 p, float scale, float strength) {
    if (strength <= 0.001) return n;
    const float2 xzTilt = float2(0.37, -0.29), xyTilt = float2(-0.31, 0.43);
    const float2 a = FastFbm2Grad((p.xz + p.y * xzTilt) * scale);
    const float2 b = FastFbm2Grad((p.xy + p.z * xyTilt) * scale);
    const float3 grad = float3(a.x + b.x, dot(a, xzTilt) + b.y, a.y + dot(b, xyTilt)) * (0.5 * scale);
    return normalize(n - (grad - n * dot(grad, n)) * strength);
}

#endif
