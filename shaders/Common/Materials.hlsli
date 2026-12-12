#ifndef WW_MATERIALS
#define WW_MATERIALS

#include "Common/SharedCB.hlsli"
#include "Common/Noise.hlsli"
#include "Common/Atmosphere.hlsli"

// Each cell has a different impact phase and centre. Its largest ring fits inside the cell.
float2 RainRing(float2 xz, float rate) {
    float3 seed = Hash23(floor(xz));
    float age = frac(time*rate + seed.z);
    float2 d = frac(xz) - (.37+.26*seed.xy);
    float r = length(d);
    float phase = (r-age*.34)*85;
    return d/max(.001,r) * sin(phase) * exp(-.11*phase*phase) * (1-age)*smoothstep(0,.12,age);
}

void WetnessAndRipples(float3 worldPos, inout float3 n, inout float3 albedo, inout float roughness, inout float specular) {
    float wet = weatherParamsA.x*smoothstep(.42,.85,n.y);
    albedo *= lerp(1,.74,wet);
    roughness = lerp(roughness,.11,wet);
    specular = max(specular,wet*.62);
    float amount = wet*weatherParamsA.y*(1-smoothstep(44,65,distance(worldPos,cameraPos)));
    if (amount > .001 && weatherParamsA.y > .05) {
        float2 ripple = RainRing(worldPos.xz*1.7,.89) + .57*RainRing(worldPos.xz*2.65+3.42,1.18);
        n = normalize(n + float3(ripple.x,0,ripple.y)*(.14*amount));
    }
}

#define MAT_GRASS     0
#define MAT_DIRT      1
#define MAT_CLIFF     2
#define MAT_FOREST    3
#define MAT_STUCCO    4
#define MAT_ROOF      5
#define MAT_BARK      6
#define MAT_FLAGSTONE 7

#ifndef WW_ANISO_WRAP_DECLARED
#define WW_ANISO_WRAP_DECLARED
SamplerState anisoWrap : register(s1);
#endif

float4 MatSample(uint layer, float2 uv) {
    Texture2DArray<float4> matArr = ResourceDescriptorHeap[55];
    return matArr.SampleBias(anisoWrap, float3(uv, float(layer)), upscaleParams.x);
}

float MaterialGradientScale() {
#ifdef WW_RVT_BAKE
    return 1;
#else
    return exp2(upscaleParams.x);
#endif
}

float4 MatSampleGrad(uint layer, float2 uv, float2 ddxUv, float2 ddyUv) {
    Texture2DArray<float4> matArr = ResourceDescriptorHeap[55];
    return matArr.SampleGrad(anisoWrap, float3(uv, float(layer)), ddxUv * MaterialGradientScale(), ddyUv * MaterialGradientScale());
}

float4 MatTriplanar(uint layer, float3 p, float3 n, float scale, float3 dpdx, float3 dpdy) {
    // Callers take world derivatives before branching on material or coverage.
    const float3 dpx = dpdx * scale, dpy = dpdy * scale;
    float3 w = pow(abs(n), 4.0);
    w /= max(w.x + w.y + w.z, 1e-5);
    w *= step(0.08, w);
    w /= max(w.x + w.y + w.z, 1e-5);
    float4 material = 0.0;
    [branch] if (w.x > 0.0) material += MatSampleGrad(layer, p.zy * scale, dpx.zy, dpy.zy) * w.x;
    [branch] if (w.y > 0.0) material += MatSampleGrad(layer, p.xz * scale, dpx.xz, dpy.xz) * w.y;
    [branch] if (w.z > 0.0) material += MatSampleGrad(layer, p.xy * scale, dpx.xy, dpy.xy) * w.z;
    return material;
}

float3 MatSampleNormalBC5(float2 rg) {
    float2 xy = rg*2-1;
    return float3(xy, sqrt(saturate(1-dot(xy,xy))));
}

// Layer 8 denotes the trim sheet, whose four bands have independent UV islands.
float2 TrimBandUv(float2 uv, float originalV) {
    float top = floor(clamp(originalV, 0, .99999)*4)*.25;
    return float2(uv.x, clamp(uv.y, top+.001, top+.249));
}
float2 SampleRh(uint layer, float2 uv, float2 dx, float2 dy) {
    if (layer == 8) {
        Texture2D<float2> trim = ResourceDescriptorHeap[270];
        return trim.SampleGrad(anisoWrap,uv,dx,dy);
    }
    Texture2DArray<float2> rh = ResourceDescriptorHeap[268];
    return rh.SampleGrad(anisoWrap,float3(uv,layer),dx,dy);
}
float2 ApplyPomUv(uint layer, float2 uv, float3 viewTS, float heightScale, float fade, float2 dx, float2 dy) {
    [branch] if (phase5Params.y <= .5 || fade <= 0 || heightScale <= 0) return uv;
    float2 delta = -viewTS.xy/max(abs(viewTS.z),.28) * (heightScale*fade/6);
    float2 pos = uv;
    float previous = 1-SampleRh(layer,pos,dx,dy).g;
    [loop] for (uint i=1; i<=6; ++i) {
        float2 next = pos+delta;
        if (layer==8) next=TrimBandUv(next,uv.y);
        float residual = 1-SampleRh(layer,next,dx,dy).g-i/6.0;
        if (residual <= 0) return lerp(pos,next,saturate(previous/max(previous-residual,.00001)));
        pos=next;
        previous=residual;
    }
    return pos;
}
float2 ApplyPomUv(uint layer, float2 uv, float3 viewTS, float heightScale, float fade) {
    return ApplyPomUv(layer,uv,viewTS,heightScale,fade,ddx(uv),ddy(uv));
}

struct PaintedSurface { float3 normal, detail; float rough; };
PaintedSurface MatTriplanarNormal(uint layer, float3 p, float3 n, float scale, float strength,
                                 float relief, float3 dpdx, float3 dpdy) {
    Texture2DArray<float2> normals = ResourceDescriptorHeap[267];
    float3 weights = pow(abs(n),4);
    weights *= step(.015, weights);
    weights /= dot(weights,1);
    float3 v = normalize(cameraPos-p);
    #ifdef WW_RVT_BAKE
    float fade = 0;
#else
    float fade = 1-smoothstep(18,36,distance(cameraPos,p));
#endif
    PaintedSurface s = (PaintedSurface)0;
    float3 perturbation = 0;
    [unroll] for (uint axis=0; axis<3; ++axis) {
        [branch] if (weights[axis]>0) {
            float3 t = axis==0 ? float3(0,0,1) : float3(1,0,0);
            float3 b = axis==1 ? float3(0,0,1) : float3(0,1,0);
            float2 uv = scale*float2(dot(p,t),dot(p,b));
            float2 dx = scale*float2(dot(dpdx,t),dot(dpdx,b))*MaterialGradientScale();
            float2 dy = scale*float2(dot(dpdy,t),dot(dpdy,b))*MaterialGradientScale();
            uv = ApplyPomUv(layer,uv,float3(dot(v,t),dot(v,b),v[axis]),relief,fade,dx,dy);
            float3 ts = MatSampleNormalBC5(normals.SampleGrad(anisoWrap,float3(uv,layer),dx,dy));
            perturbation += weights[axis]*(ts.x*t+ts.y*b)/max(ts.z,.35);
            s.rough += weights[axis]*SampleRh(layer,uv,dx,dy).r;
            Texture2DArray<float4> detail = ResourceDescriptorHeap[55];
            s.detail += weights[axis]*detail.SampleGrad(anisoWrap,float3(uv,layer),dx,dy).rgb*2;
        }
    }
    s.normal = normalize(n + strength*(perturbation - n*dot(n,perturbation)));
    return s;
}

float3 MatDetail(float4 s) {
    return s.rgb * 2.0;
}

float3 ReflectedSkyWithClouds(float3 worldPos, float3 reflectionDir) {
    const float3 dir = normalize(float3(reflectionDir.x, max(0.008, reflectionDir.y), reflectionDir.z));
    float3 sky = Atmosphere(dir) + NightSky(dir) * 0.85;
    const float sunCos = saturate(dot(dir, sunDir));
    sky += sunColor * sunIntensity * pow(sunCos, 42.0) * 0.65;
    sky += float3(0.75, 0.86, 1.0) * moonIntensity * pow(saturate(dot(dir, moonDir)), 64.0) * 0.75;

    const float2 drift = windParams.w * float2(1.0, 0.42);
    const float cloudDist = 820.0 / max(dir.y, 0.045);
    const float2 cloudXZ = worldPos.xz + dir.xz * cloudDist + drift;
    const float macro = SharedCloudMacro(cloudXZ);
    const float thresh = lerp(0.68, 0.56, cloudCoverage) + starVisibility * 0.06;
    const float cMask = smoothstep(thresh, thresh + 0.19, macro) * smoothstep(0.015, 0.16, dir.y) *
                        (1.0 - smoothstep(10000.0, 22000.0, cloudDist));
    const float twilight = TwilightBand();
    const float3 cSun = lerp(sunColor, float3(1.0, 0.54, 0.24), twilight * 0.75);
    const float3 cCol = lerp(ambientSkyColor * 0.55, float3(0.20, 0.14, 0.34), twilight) +
                        cSun * sunIntensity * (0.42 + 0.55 * pow(sunCos, 3.0)) +
                        float3(0.24, 0.36, 0.68) * moonIntensity * 0.32 +
                        lerp(float3(0.10, 0.42, 0.72), float3(0.68, 0.18, 0.48), saturate(dir.x * 0.5 + 0.5)) *
                        exp(-dot(cloudXZ, cloudXZ) / (950.0 * 950.0)) * starVisibility * 0.24;
    sky = lerp(sky, cCol, cMask * lerp(0.74, 0.34, starVisibility));
    return sky;
}

float WaterFresnel(float3 n, float3 v) {
    return 0.02 + 0.98 * pow(1.0 - saturate(dot(n, v)), 5.0);
}

// Negative alpha marks a half-resolution tile with no visible water.
float4 SampleWaterLighting(float2 pixel, float3 p, float3 reflectionDir, bool trace) {
    if (trace) {
        Texture2D<float4> lighting = ResourceDescriptorHeap[166];
        const int2 last = int2((uint2(screenSize) + 1u) / 2u) - 1;
        const float2 pos = pixel * 0.5 - 0.5;
        const int2 base = int2(floor(pos));
        const float2 f = frac(pos);
        float4 sum = 0.0;
        float weight = 0.0;
        [unroll] for (int y = 0; y < 2; ++y) {
            [unroll] for (int x = 0; x < 2; ++x) {
                const float4 tap = lighting.Load(int3(clamp(base + int2(x, y), 0, last), 0));
                if (tap.a >= 0.0) {
                    const float w = (x ? f.x : 1.0 - f.x) * (y ? f.y : 1.0 - f.y);
                    sum += tap * w;
                    weight += w;
                }
            }
        }
        [branch] if (weight > 0.0) return sum / weight;
    }
    return float4(ReflectedSkyWithClouds(p, reflectionDir), 1.0);
}

#endif
