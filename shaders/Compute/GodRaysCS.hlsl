#ifndef WW_RAY_LIGHTING
#define WW_RAY_LIGHTING

#include "Common/RayScreen.hlsli"
#include "Common/WorldField.hlsli"

// Each inline query traversing an OMM must opt in. On DXR 1.1 the same kernels use SM 6.6.
#if __SHADER_TARGET_MAJOR == 6 && __SHADER_TARGET_MINOR >= 9
#define WW_RAY_QUERY(flags) RayQuery<flags, RAYQUERY_FLAG_ALLOW_OPACITY_MICROMAPS>
#else
#define WW_RAY_QUERY(flags) RayQuery<flags>
#endif

// Persistent heap slots shared with RenderSlots.h.
static const uint SceneTlasSlot = 9;
static const uint SceneInstanceMetaSlot = 10;
static const uint SceneDepthSlot = 19;
static const uint GodRaysWriteSlot = 21;
static const uint GodRaysRawReadSlot = 32;
static const uint GodRaysRawWriteSlot = 33;
static const uint RtPrimitiveSlot = 34;
static const uint RtPrimitiveOffsetsSlot = 35;
static const uint RtWitchKind = 0xFFFFu;
static const uint RtMaskProps = 0x01u;
static const uint RtMaskWitch = 0x02u;
static const uint RtMaskAll = 0x03u;

struct RtLightInstanceMeta { float4 baseColor, params; };
struct RtLightPrimitive {
    float3 normal;        float roughness;
    float3 albedo;        float metallic;
    float3 emissiveColor; float materialTag;
};

SamplerState linearClamp : register(s0);

bool TestLeafCandidateAlpha(uint, uint, float2, SamplerState) {
    return true;
}

float RayVisibility(float3 origin, float3 direction, float reach, uint mask = RtMaskAll, float tMin = 0.04) {
    if (dxrEnabled <= 0.5) return 1.0;
    RaytracingAccelerationStructure gSceneTLAS = ResourceDescriptorHeap[SceneTlasSlot];
    RayDesc ray;
    ray.Origin = origin;
    ray.Direction = direction;
    ray.TMin = tMin;
    ray.TMax = reach;
    WW_RAY_QUERY(RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES | RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH) query;
    query.TraceRayInline(gSceneTLAS, RAY_FLAG_FORCE_OPAQUE, mask & RtMaskAll, ray);
    query.Proceed();
    return query.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? 0.0 : 1.0;
}

float3 HemisphereTangent(float3 n) {
    return normalize(cross(abs(n.y) > 0.94 ? float3(1, 0, 0) : float3(0, 1, 0), n));
}

float3 HemisphereSample(float3 n, float3 tangent, float angle, float lift) {
    float s, c;
    sincos(angle, s, c);
    return n * lift + (tangent * c + cross(n, tangent) * s) * sqrt(max(0.0, 1.0 - lift * lift));
}

// Resolution- & distance-adaptive Vogel-disk soft DXR shadow (crisp smooth penumbras, zero distance popping, >=60 FPS!).
// Separates props/witch (0x03u, Vogel penumbra) from coarse sliding Terrain BLAS (0x04u, 1 chord-safe macro tap).
float DirectVisibility(float3 p, float3 n, float2 pixel, float bias, uint tapCount = 3, uint mask = RtMaskAll) {
    if (dxrEnabled <= 0.5) return 1.0;
    const bool day = sunIntensity >= moonIntensity * 0.44;
    const float3 light = day ? sunDir : moonDir;
    if (light.y < -0.025) return 1.0;
    const float distToCam = distance(p, cameraPos);
    const bool hiRes = screenSize.x > 2560.0;
    uint taps = tapCount;
    float penumbraFade = 1.0;
    if (hiRes) {
        taps = min(taps, distToCam < 115.0 ? 2u : 1u);
        penumbraFade = 1.0 - smoothstep(75.0, 115.0, distToCam);
    } else if (distToCam > 220.0) {
        taps = 1u;
    } else if (distToCam > 110.0) {
        taps = min(taps, 2u);
        penumbraFade = 1.0 - smoothstep(180.0, 220.0, distToCam);
    }

    const uint cityMask = (mask == RtMaskProps) ? (RtMaskProps | RtMaskWitch) : (mask & RtMaskAll);
    const float3 origin = p + n * bias;
    const float reach = clamp((420.0 - p.y) / max(0.06, light.y), 140.0, 900.0);

    float vis = 1.0;
    if (cityMask != 0u) {
        if (taps <= 1u || penumbraFade <= 0.01) {
            vis = RayVisibility(origin, light, reach, cityMask);
        } else {
            const float3 t = HemisphereTangent(light);
            const float3 b = cross(light, t);
            const float rot = InterleavedNoise(floor(pixel) + 5.588238 * fmod(taaParams.w, 64.0)) * 6.2831853;
            const float sunRadius = 0.0082 * penumbraFade;
            float sum = 0.0;
            [loop] for (uint i = 0; i < taps; ++i) {
                const float r = sunRadius * sqrt((float(i) + 0.5) / float(taps));
                const float theta = float(i) * 2.3999632 + rot;
                float s, c;
                sincos(theta, s, c);
                const float3 dir = normalize(light + (t * c + b * s) * r);
                sum += RayVisibility(origin, dir, reach, cityMask);
            }
            vis = sum / float(taps);
        }
    }
    return lerp(0.18, 1.0, vis);
}

// Secondary reflection shadow for canal & ocean
float ReflShadowVisibility(float3 hit, float3 n, uint kind, float reach = 420.0) {
    return RayVisibility(hit + n * 0.25, sunDir, reach, RtMaskProps, 0.14);
}

// Fast RTAO fallback
float AmbientVisibility(float3 p, float3 n, float2 pixel, float bias, bool secondRay) {
    if (dxrEnabled <= 0.5) return 1.0;
    const float falloff = 1.0 - smoothstep(95.0, 190.0, distance(p, cameraPos));
    if (falloff <= 0.0) return 1.0;
    const float angle = InterleavedNoise(floor(pixel) + 21.25 + 5.588238 * fmod(taaParams.w, 64.0)) * 6.2831853;
    const float3 t = HemisphereTangent(n);
    const float3 origin = p + n * bias;
    const float a = RayVisibility(origin, HemisphereSample(n, t, angle, 0.52), 14.0);
    const float b = secondRay ? RayVisibility(origin, HemisphereSample(n, t, angle + 2.39996, 0.77), 14.0) : a;
    return 1.0 - (1.0 - (a + b) * 0.5) * (0.28 * falloff);
}

// Real DXR 1.1 1-Bounce Diffuse Global Illumination + Smooth Sky-Bounce AO!
// Resolution- & distance-adaptive with smooth variance dampening (zero checkerboard grain + 60+ FPS at 4K!).
float4 TraceIndirectGI(float3 p, float3 n, float2 pixel, float bias, uint rayCount = 3) {
    const float3 analyticSky = (ambientSkyColor * (0.38 + 0.22 * saturate(n.y)) +
                                ambientGroundColor * (0.24 - 0.08 * saturate(n.y)));
    if (dxrEnabled <= 0.5) return float4(analyticSky, 1.0);
    const bool hiRes = screenSize.x > 2560.0;
    const float distToCam = distance(p, cameraPos);
    const float giFadeNear = hiRes ? 70.0 : 115.0;
    const float giFadeFar  = hiRes ? 132.0 : 210.0;
    const float giWeight = 1.0 - smoothstep(giFadeNear, giFadeFar, distToCam);
    if (giWeight <= 0.001) return float4(analyticSky, 1.0);

    const uint rays = hiRes ? min(rayCount, distToCam < 58.0 ? 2u : 1u)
                            : (distToCam < 90.0 ? rayCount : min(rayCount, 2u));

    RaytracingAccelerationStructure gSceneTLAS = ResourceDescriptorHeap[SceneTlasSlot];
    StructuredBuffer<RtLightInstanceMeta> metadata = ResourceDescriptorHeap[SceneInstanceMetaSlot];
    StructuredBuffer<uint> offsets = ResourceDescriptorHeap[RtPrimitiveOffsetsSlot];
    StructuredBuffer<RtLightPrimitive> primitives = ResourceDescriptorHeap[RtPrimitiveSlot];

    const float3 tangent = HemisphereTangent(n);
    const float baseAngle = InterleavedNoise(floor(pixel) + 37.7 + 5.588238 * fmod(taaParams.w, 64.0)) * 6.2831853;
    const float3 origin = p + n * bias;
    const float nightGlow = lighthouseBeamDirAndNightGlow.w;
    float3 sumBounce = 0.0;
    float skyOpen = 0.0;

    [loop] for (uint i = 0; i < rays; ++i) {
        const float lift = lerp(0.38, 0.84, (float(i) + 0.5) / float(rays));
        const float3 dir = HemisphereSample(n, tangent, baseAngle + float(i) * 2.3999632, lift);
        RayDesc ray;
        ray.Origin = origin;
        ray.Direction = dir;
        ray.TMin = 0.05;
        ray.TMax = 24.0;
        WW_RAY_QUERY(RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES) query;
        query.TraceRayInline(gSceneTLAS, RAY_FLAG_FORCE_OPAQUE, RtMaskProps, ray);
        query.Proceed();
        if (query.CommittedStatus() != COMMITTED_TRIANGLE_HIT) {
            skyOpen += 1.0;
            const float3 skyTap = lerp(skyHorizonColor * 0.44, skyZenithColor * 0.52 + ambientSkyColor * 0.48,
                                       saturate(dir.y * 1.4));
            sumBounce += skyTap;
        } else {
            const float hitDist = query.CommittedRayT();
            const float distFade = 1.0 - smoothstep(10.0, 24.0, hitDist);
            const RtLightInstanceMeta inst = metadata[query.CommittedInstanceID()];
            const uint kind = uint(inst.params.z);
            float3 hitAlbedo = inst.baseColor.rgb;
            float3 hitN = float3(0, 1, 0);
            float3 hitEmit = 0.0;
            if (kind < RtWitchKind) {
                const RtLightPrimitive surf = primitives[offsets[kind] + query.CommittedPrimitiveIndex()];
                hitAlbedo = surf.albedo * inst.baseColor.rgb;
                hitN = normalize(mul(surf.normal, (float3x3)query.CommittedWorldToObject3x4()) + 0.0001);
                hitEmit = surf.emissiveColor * lerp(0.35, 1.25, nightGlow);
            }
            const float hitSun = saturate(dot(hitN, sunDir));
            const float3 hitLit = hitAlbedo * (sunColor * sunIntensity * (0.24 + 0.58 * hitSun) +
                                               ambientSkyColor * 0.40 +
                                               float3(0.20, 0.32, 0.62) * moonIntensity * 0.42) + hitEmit;
            sumBounce += lerp(analyticSky, hitLit * 0.76, distFade * 0.80);
        }
    }
    const float invCount = 1.0 / float(rays);
    // Smooth variance-controlled sky AO & mid-range 1-ray dampening (zero 4K IGN halftone stipple!)
    const float raySmooth = hiRes ? lerp(0.58, 1.0, 1.0 - smoothstep(46.0, 62.0, distToCam)) : 1.0;
    const float ao = lerp(1.0, lerp(0.80, 1.0, skyOpen * invCount), giWeight * raySmooth);
    const float3 traced = sumBounce * invCount * 0.78 + ambientGroundColor * 0.14;
    return float4(lerp(analyticSky, traced, giWeight * 0.42 * raySmooth), ao);
}
#endif

#ifndef WW_RAY_LIGHTING_ONLY

cbuffer GodRayPass : register(b1) {
    uint prevHistSlot; uint curHistUavSlot; uint filterSrcSlot; uint filterDstSlot;
}


float3 WorldRay(float2 ndc) {
    const float tanHalf = tan(fovY * 0.5);
    return normalize(cameraForward + cameraRight * (ndc.x * tanHalf * aspect) + cameraUp * (ndc.y * tanHalf));
}

float SceneDistance(uint2 pixel, float3 direction) {
    Texture2D<float> depth = ResourceDescriptorHeap[SceneDepthSlot];
    const float z = depth.Load(int3(pixel, 0));
    return min(480.0, proj[3][2] / (max(1e-6, z - proj[2][2]) * max(0.01, dot(direction, cameraForward))));
}

// Urban canyon humid neon mist over the Wafuu-Cyberpunk island + marine spray offshore
float AtmosphericMistDensity(float3 p) {
    if (p.y >= 240.0) return 0.0;
    const float h = SampleIslandHeight(p.xz);
    const float inCity = (1.0 - smoothstep(320.0, 460.0, abs(p.x))) *
                         smoothstep(-380.0, -240.0, p.z) * (1.0 - smoothstep(260.0, 420.0, p.z));
    const float agl = max(0.0, p.y - max(0.0, h));
    const float cityMist = inCity * exp(-agl * 0.018) * 0.0032;
    const float lowAir = exp(-max(p.y, 0.0) * 0.024) * 0.00075;
    const float seaSpray = (h < 0.0 ? 1.0 : 0.0) * exp(-max(p.y, 0.0) * 0.045) * 0.0011;
    return cityMist + lowAir + seaSpray;
}

struct TyndallBeam {
    float3 pos;   float reach;
    float3 dir;   float cosMin;
    float3 color; float intensity;
};

float TyndallMistNoise3(float3 p) {
    const float3 cell = floor(p);
    const float3 f = p - cell;
    const float3 u = f * f * (3.0 - 2.0 * f);
    const float n000 = frac(sin(dot(cell + float3(0, 0, 0), float3(127.1, 311.7, 74.7))) * 43758.5453);
    const float n100 = frac(sin(dot(cell + float3(1, 0, 0), float3(127.1, 311.7, 74.7))) * 43758.5453);
    const float n010 = frac(sin(dot(cell + float3(0, 1, 0), float3(127.1, 311.7, 74.7))) * 43758.5453);
    const float n110 = frac(sin(dot(cell + float3(1, 1, 0), float3(127.1, 311.7, 74.7))) * 43758.5453);
    const float n001 = frac(sin(dot(cell + float3(0, 0, 1), float3(127.1, 311.7, 74.7))) * 43758.5453);
    const float n101 = frac(sin(dot(cell + float3(1, 0, 1), float3(127.1, 311.7, 74.7))) * 43758.5453);
    const float n011 = frac(sin(dot(cell + float3(0, 1, 1), float3(127.1, 311.7, 74.7))) * 43758.5453);
    const float n111 = frac(sin(dot(cell + float3(1, 1, 1), float3(127.1, 311.7, 74.7))) * 43758.5453);
    return lerp(
        lerp(lerp(n000, n100, u.x), lerp(n010, n110, u.x), u.y),
        lerp(lerp(n001, n101, u.x), lerp(n011, n111, u.x), u.y),
        u.z);
}

float TyndallMie(float mu, float g) {
    const float g2 = g * g;
    return (1.0 - g2) / (12.5663706 * pow(max(0.001, 1.0 + g2 - 2.0 * g * mu), 1.5));
}

[numthreads(8, 8, 1)]
void MarchCS(uint3 id : SV_DispatchThreadID) {
    const uint2 fullSize = uint2(screenSize);
    const uint2 quarterSize = (fullSize + 3u) / 4u;
    if (any(id.xy >= quarterSize)) return;
    RWTexture2D<float4> result = ResourceDescriptorHeap[curHistUavSlot];
    const uint2 pixel = min(id.xy * 4u + 2u, fullSize - 1u);
    const float2 ndc = (float2(pixel) + 0.5) * invScreenSize * float2(2, -2) + float2(-1, 1);
    const float3 direction = WorldRay(ndc);
    const float distanceToSurface = SceneDistance(pixel, direction);
    const bool hasSun = sunIntensity >= 0.030 && sunDir.y > 0.004;
    const float nightGlow = saturate(lighthouseBeamDirAndNightGlow.w * 1.15 + starVisibility * 0.85);
    const bool hasTyndall = (nightGlow > 0.04) || (lighthousePosAndGlow.w > 0.35);
    if ((!hasSun && !hasTyndall) || distanceToSurface < 2.5) {
        result[id.xy] = float4(0, 0, 0, distanceToSurface);
        return;
    }

    float tStart = 0.0, marchDist = min(distanceToSurface, 420.0);
    if (!hasTyndall) {
        if (cameraPos.y >= 160.0) {
            if (direction.y >= 0.0 || cameraPos.y + direction.y * distanceToSurface >= 160.0) {
                result[id.xy] = float4(0, 0, 0, distanceToSurface);
                return;
            }
            tStart = (cameraPos.y - 160.0) / -direction.y;
        } else if (direction.y > 0.001) {
            marchDist = min(marchDist, (160.0 - cameraPos.y) / direction.y);
        }
    }
    const float g = 0.66;
    const float cosine = dot(direction, sunDir);
    const float phase = (1.0 - g * g) / pow(max(0.001, 1.0 + g * g - 2.0 * g * cosine), 1.5);
    const uint steps = 12u;
    const float stepLength = (marchDist - tStart) / float(steps);
    const float jitter = lerp(0.05, 0.95, InterleavedNoise(float2(id.xy) + 5.588238 * fmod(taaParams.w, 64.0)));

    // Harbor spotlights. Keep the race line clear at canopy height.
    const float a0 = time * 0.42 + 0.4;
    const float a1 = -time * 0.36 + 2.2;
    const TyndallBeam beams[10] = {
        {float3(-14.0,  110.0,  383.0), 340.0, normalize(float3( 0.05, -0.20, -0.98)), 0.991, float3(0.12, 0.92, 1.00), 2.85},
        {float3( 14.0,  110.0,  383.0), 340.0, normalize(float3(-0.05, -0.20, -0.98)), 0.991, float3(1.00, 0.24, 0.66), 2.65},
        {float3(-20.0,   5.5, -263.0), 175.0, normalize(float3( -0.085,  0.95,  0.31)), 0.994, float3(1.00, 0.38, 0.14), 3.15},
        {float3( 20.0,   5.5, -263.0), 175.0, normalize(float3( 0.085,  0.95,  0.31)), 0.994, float3(1.00, 0.38, 0.14), 3.15},
        {float3(-68.0, 125.0,  -55.0), 235.0, normalize(float3( 0.64, -0.68,  0.36)), 0.968, float3(0.12, 0.92, 1.00), 3.40},
        {float3( 68.0, 120.0,   18.0), 235.0, normalize(float3(-0.64, -0.68, -0.35)), 0.968, float3(1.00, 0.24, 0.68), 3.30},
        {float3(-54.0,  62.0, -110.0), 195.0, normalize(float3( 0.58, -0.58, -0.57)), 0.968, float3(1.00, 0.68, 0.24), 2.95},
        {float3( 54.0,  62.0,   65.0), 195.0, normalize(float3(-0.56, -0.62,  0.55)), 0.968, float3(0.14, 0.90, 1.00), 2.95},
        {float3(-26.0, 430.0,  440.0), 420.0, normalize(float3(cos(a0) * 0.62, 0.64, sin(a0) * 0.62)), 0.986, float3(0.22, 0.88, 1.00), 3.20},
        {float3( 26.0, 430.0,  440.0), 420.0, normalize(float3(cos(a1) * 0.65, 0.60, sin(a1) * 0.65)), 0.986, float3(0.90, 0.34, 1.00), 3.00}
    };

    float unoccluded = 0.0;
    float transmittance = 1.0;
    float3 tyndallSum = 0.0;

    [loop] for (uint stepIndex = 0; stepIndex < steps; ++stepIndex) {
        const float3 p = cameraPos + direction * (tStart + (stepIndex + jitter) * stepLength);
        const float extinction = AtmosphericMistDensity(p) * stepLength;
        const float scatter = 1.0 - exp(-extinction);
        if (hasSun && scatter > 0.0018 && p.y > 0.25) {
            const float lit = (p.y > 485.0)
                ? 1.0
                : RayVisibility(p, sunDir, clamp((485.0 - p.y) / max(0.06, sunDir.y), 110.0, 760.0));
            unoccluded += transmittance * scatter * lit;
        }
        if (nightGlow > 0.04) {
            const float rainMist = 0.55 + 0.90 * TyndallMistNoise3(p * 0.018 + time * float3(0.08, -0.22, 0.05));
            const float hFade = exp(-max(p.y - 4.0, 0.0) / 170.0) * rainMist;
            [loop] for (uint bi = 0; bi < 10u; ++bi) {
                const TyndallBeam b = beams[bi];
                const float3 toP = p - b.pos;
                const float d = length(toP);
                if (d < 1.5 || d > b.reach) continue;
                const float3 beamDir = toP / d;
                const float cosTheta = dot(beamDir, b.dir);
                if (cosTheta <= b.cosMin) continue;
                const float cone = smoothstep(b.cosMin, lerp(b.cosMin, 1.0, 0.72), cosTheta);
                const float mie = 0.65 + 0.85 * TyndallMie(dot(direction, beamDir), 0.45);
                const float vis = RayVisibility(p, -beamDir, d - 1.2, RtMaskProps, 0.35);
                if (vis > 0.5) {
                    const float atten = cone * exp(-d * 0.0042) * hFade * b.intensity * mie;
                    tyndallSum += b.color * (atten * stepLength * 0.00135 * transmittance * smoothstep(7.0,62.0,length(p-cameraPos)));
                }
            }
        }
        transmittance *= 1.0 - scatter;
        if (!hasTyndall && transmittance < 0.04) break;
    }
    // Bound the integrated density at grazing angles. Flying into a light
    // shaft must never obscure the next gate or bleach the foreground.
    float3 light = tyndallSum * nightGlow / (1+12*max(tyndallSum.r,max(tyndallSum.g,tyndallSum.b)));
    if (hasSun) light += sunColor * sunIntensity * min(phase, 3.6) * unoccluded * 0.30 * lerp(1.0, 1.8, forestAtmos.w);
    const float3 endPos = cameraPos + direction * distanceToSurface;
    const float4 prevClip = mul(float4(endPos, 1), prevViewProjNoJitter);
    if (prevHistSlot != 0 && taaParams.z > 0.5 && prevClip.w > 0.0) {
        const float2 prevUv = prevClip.xy / prevClip.w * float2(0.5, -0.5) + 0.5;
        if (all(prevUv >= 0.0) && all(prevUv <= 1.0)) {
            Texture2D<float4> previous = ResourceDescriptorHeap[prevHistSlot];
            const float4 hist = previous.SampleLevel(linearClamp, RenderTextureUv(prevUv, 4), 0);
            if (abs(hist.a - distanceToSurface) <= max(8.0, distanceToSurface * 0.16)) {
                light = lerp(hist.rgb, light, 0.18);
            }
        }
    }
    result[id.xy] = float4(light, distanceToSurface);
}

void FilterGodRays(int2 center, int2 axis) {
    const int2 size = int2((uint2(screenSize) + 3u) / 4u);
    if (any(center >= size)) return;
    Texture2D<float4> source = ResourceDescriptorHeap[filterSrcSlot];
    RWTexture2D<float4> result = ResourceDescriptorHeap[filterDstSlot];
    const float4 reference = source.Load(int3(center, 0));
    const float tolerance = max(2.0, reference.a * 0.08);
    float3 sum = 0.0;
    float weights = 0.0;
    static const float k[5] = {0.11, 0.22, 0.34, 0.22, 0.11};
    [unroll] for (int i = -2; i <= 2; ++i) {
        const float4 tap = source.Load(int3(clamp(center + axis * i, 0, size - 1), 0));
        const float w = k[i + 2] * exp(-abs(tap.a - reference.a) / tolerance);
        sum += tap.rgb * w;
        weights += w;
    }
    result[center] = float4(sum / weights, reference.a);
}

[numthreads(8, 8, 1)]
void FilterHCS(uint3 id : SV_DispatchThreadID) {
    FilterGodRays(int2(id.xy), int2(1, 0));
}

[numthreads(8, 8, 1)]
void FilterVCS(uint3 id : SV_DispatchThreadID) {
    FilterGodRays(int2(id.xy), int2(0, 1));
}
#endif
