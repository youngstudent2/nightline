#define WW_RAY_LIGHTING_ONLY
#include "Compute/GodRaysCS.hlsl"
#include "Common/Materials.hlsli"

cbuffer WaterReflectionPass : register(b1) { uint witchMaterialSlot, witchIndexSlot, historyPrevSlot, historyWriteSlot, historyCurSlot; }


#include "Common/DdgiSample.hlsli"
#include "Common/RtCityHit.hlsli"

// DXR reflections include the moving glider and the city primitive table.
float3 TraceWaterReflection(float3 worldPos, float3 reflectionDir, float fresnel, uint waterClass, out float hitDist) {
    hitDist = 1200.0;
    const bool ocean = waterClass == 1u;
    const float3 fallback = ReflectedSkyWithClouds(worldPos, reflectionDir);
    [branch] if (fresnel < 0.005) return fallback;

    RaytracingAccelerationStructure gSceneTLAS = ResourceDescriptorHeap[SceneTlasSlot];
    RayDesc ray;
    ray.Origin = worldPos + float3(0.0, ocean ? 0.08 : 0.09, 0.0);
    ray.Direction = reflectionDir;
    ray.TMin = ocean ? 0.08 : 0.10;
    ray.TMax = ocean ? 2200.0 : 2400.0;
    WW_RAY_QUERY(RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES) query;
    query.TraceRayInline(gSceneTLAS, RAY_FLAG_FORCE_OPAQUE, RtMaskAll, ray);
    query.Proceed();
    if (query.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return fallback;

    const float travel = query.CommittedRayT();
    const float3 hit = ray.Origin + ray.Direction * travel;
    if (hit.y < (ocean ? -0.25 : worldPos.y - 0.35)) return fallback;

    hitDist = travel;
    StructuredBuffer<RtLightInstanceMeta> metadata = ResourceDescriptorHeap[SceneInstanceMetaSlot];
    const RtLightInstanceMeta instance = metadata[query.CommittedInstanceID()];
    const uint kind = uint(instance.params.z);

    float3 lit = fallback;
    if (kind < RtWitchKind) {
        float3 hitN;
        float hitR;
        const bool shadowSun = (sunIntensity > 0.05 && travel < 340.0 && fresnel > 0.06);
        lit = ShadeCityRtHit(kind, query.CommittedPrimitiveIndex(), query.CommittedTriangleBarycentrics(),
                             hit, ray.Direction, (float3x4)query.CommittedWorldToObject3x4(),
                             instance.baseColor, travel, true, shadowSun, hitN, hitR);
    }

    const float haze = 1.0 - exp(-travel * fogDensity * (ocean ? 0.35 : 0.28));
    return lerp(lit, fallback, haze * (ocean ? 0.28 : 0.24));
}

// Decode OceanDepthPS's square-root slope encoding. The ocean normal is
// continuous in world space. A new unbounded GGX sample each frame produces
// severe fireflies when neon signs are only a few texels wide.
float3 OceanNormal(float4 packed) {
    float3 n = packed.xyz*2-1;
    n.xz *= abs(n.xz);
    return normalize(n);
}

float3 OceanMirror(float3 incident,float3 n) {
    float3 ray = reflect(incident,n);
    return normalize(float3(ray.x,max(.004,ray.y),ray.z));
}

// Align each reflection ray with the wet portion of its half-res tile.
// Averaging the reverse-Z plane also avoids magnifying every individual
// capillary or 10-bit quantization step into a several-metre displacement.
float3 TileWorld(float2 pixel, float viewDepth) {
    float2 xy = pixel*invScreenSize*float2(2,-2)+float2(-1,1)-taaParams.xy;
    return cameraPos + (cameraForward + xy.x*invViewProj[0].xyz + xy.y*invViewProj[1].xyz)*viewDepth;
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= (uint2(screenSize) + 1u) / 2u)) return;
    RWTexture2D<float4> result = ResourceDescriptorHeap[159];
    RWTexture2D<float4> meta = ResourceDescriptorHeap[161];
    Texture2D<float4> normals = ResourceDescriptorHeap[62];
    Texture2D<float> depth = ResourceDescriptorHeap[SceneDepthSlot];
    float2 pixelSum = 0;
    float3 slopes = 0;
    float samples = 0, zsum = 0;
    [unroll] for (uint i=0; i<4; ++i) {
        uint2 px = min(id.xy*2+kOffset[i],uint2(screenSize)-1);
        float4 gn = normals.Load(int3(px,0));
        if (gn.a<=.15) continue;
        slopes += OceanNormal(gn);
        zsum += depth.Load(int3(px,0));
        pixelSum += float2(px)+.5;
        samples++;
    }
    [branch] if (samples<.5) {
        result[id.xy] = float4(0, 0, 0, -1);
        meta[id.xy] = 0;
        return;
    }
    const float viewDepth = OpticalViewDepth(zsum/samples);
    const float3 p = TileWorld(pixelSum/samples, viewDepth);
    const float3 n = normalize(slopes);
    const uint waterClass = 1u;
    const float3 eye = cameraPos - p;
    const float dist = length(eye);
    const float3 v = eye / max(dist, 0.001);
    const float inCanal = (1-smoothstep(43,52,abs(p.x))) * smoothstep(-1550,-1310,p.z)
                        * (1-smoothstep(210,222,p.z));
    const float roughness = lerp(.022,.004+.002*weatherParamsA.y,inCanal);
    float hitDist;
    const float3 reflection = min(TraceWaterReflection(p, OceanMirror(-v,n),
                                                      WaterFresnel(n, v), waterClass, hitDist), 6.0);
    meta[id.xy] = float4(hitDist, viewDepth, n.y, roughness);
    const float3 light = sunIntensity >= moonIntensity * 0.44 ? sunDir : moonDir;
    float waterDirectVis = 1.0;
    [branch] if (dist < 2100.0 && light.y >= -0.025) {
        const float reach = clamp((485.0 - p.y) / max(0.06, light.y), 160.0, 1200.0);
        // One solar-disk sample per half pixel. Interleaved quadrants and TAA resolve the
        // original soft penumbra without tracing a second ray across distant water.
        const float phase = frac((taaParams.w + 0.5) * 0.61803399);
        const uint quadrant = (id.x & 1u) + 2u * (id.y & 1u);
        const float angle = 6.2831853 * (phase + float(quadrant) * 0.25);
        float s, c;
        sincos(angle, s, c);
        const float3 tangent = HemisphereTangent(light);
        const float3 disk = tangent * c + cross(light, tangent) * s;
        const float3 sampleDir = normalize(light + disk * (0.0082 * 0.70710678));
        const float vis = RayVisibility(p + float3(0, 0.25, 0), sampleDir, reach, RtMaskAll, 0.35);
        waterDirectVis = lerp(vis, 1.0, smoothstep(1600.0, 2100.0, dist));
    }
    // Reuse the four solar-disk samples in this compute quad for a soft penumbra.
    // Dry or out-of-bounds neighbors have already exited; exclude their inactive lanes.
    const uint4 active = WaveActiveBallot(true);
    const uint quadBase = WaveGetLaneIndex() & ~3u;
    const uint activeQuad = (active[quadBase >> 5u] >> (quadBase & 31u)) & 15u;
    const float3 surface = float3(waterDirectVis, dist, float(waterClass));
    float visSum = 0.0, visCount = 0.0;
    [unroll] for (uint i = 0; i < 4; ++i) {
        const float3 tap = QuadReadLaneAt(surface, i);
        if ((activeQuad & (1u << i)) && tap.z == surface.z && abs(tap.y - dist) < max(2.0, dist * 0.06)) {
            visSum += tap.x;
            visCount += 1.0;
        }
    }
    result[id.xy] = float4(reflection, saturate(visSum / max(visCount, 1.0)));
}

bool OnScreen(float2 uv) { return all(uv >= 0) && all(uv < 1); }

bool MatchingWaterSurface(float4 previous, float4 current, float previousDepth) {
    return previous.w > 0 && abs(previous.w-current.w) < 0.018 &&
           abs(previous.y-previousDepth) < max(0.5, previousDepth*0.06) && abs(previous.z-current.z) < 0.12;
}

[numthreads(8, 8, 1)]
void WaterReflTemporalCS(uint3 id : SV_DispatchThreadID) {
    int2 tile = int2(id.xy), size = (int2(screenSize)+1)/2;
    if (any(tile >= size)) return;
    Texture2D<float4> rawTex = ResourceDescriptorHeap[158];
    Texture2D<float4> metadata = ResourceDescriptorHeap[160];
    Texture2D<float4> previousMeta = ResourceDescriptorHeap[193];
    Texture2D<float4> previous = ResourceDescriptorHeap[historyPrevSlot];
    RWTexture2D<float4> output = ResourceDescriptorHeap[historyWriteSlot];
    float4 raw = rawTex.Load(int3(tile,0));
    if (raw.a < 0 || taaParams.z <= 0.5) { output[tile] = raw; return; }

    float4 meta = metadata.Load(int3(tile,0));
    float2 pixel = float2(tile*2)+1;
    float3 p = TileWorld(pixel,meta.y);
    float4 surfacePrev = mul(float4(p,1), prevViewProjNoJitter);
    float2 currUv = pixel*invScreenSize - taaParams.xy*float2(.5,-.5);
    float2 surfaceUv = surfacePrev.xy/max(1e-6,surfacePrev.w)*float2(.5,-.5)+.5;
    if (!OnScreen(surfaceUv) || surfacePrev.w <= 0) { output[tile] = raw; return; }

    int2 surfaceTile = RenderPixel(surfaceUv + jitterParams.zw * invScreenSize)/2;
    float4 surfaceHist = previous.Load(int3(surfaceTile,0));
    if (surfaceHist.a < 0 || !MatchingWaterSurface(previousMeta.Load(int3(surfaceTile,0)), meta, surfacePrev.w)) {
        output[tile] = raw;
        return;
    }

    // A reflected object has a virtual image *behind* the water plane.
    // Reproject that point along the incident ray, not the actual object
    // above the water. In particular this handles changes in camera height.
    float3 virtualPos = p + normalize(p-cameraPos)*min(meta.x,1300);
    float4 hitPrev = mul(float4(virtualPos,1), prevViewProjNoJitter);
    float4 hist = surfaceHist;
    float confidence = 0;
    if (hitPrev.w>1e-5) {
        float2 uv = hitPrev.xy/hitPrev.w * float2(.5,-.5) + .5 + jitterParams.zw*invScreenSize;
        if (OnScreen(uv)) {
            // Reproject in continuous half-tile coordinates, rejecting
            // land, occluders and different reflected depths per tap.
            // Nearest-neighbour history hopped by two pixels at a time.
            float2 at=uv*screenSize*.5-.5;
            int2 base=int2(floor(at));
            float2 t=frac(at);
            float4 gather=0;
            [unroll] for(int i=0;i<4;++i) {
                int2 offset=int2(i&1,i>>1);
                int2 q=clamp(base+offset,0,size-1);
                float4 m=previousMeta.Load(int3(q,0));
                if(m.w<=0 || abs(m.w-meta.w)>=.012 || abs(m.z-meta.z)>=.055 ||
                   abs(m.x-meta.x)>max(2.5,.12*meta.x)) continue;
                float4 tap=previous.Load(int3(q,0));
                if(tap.a<0) continue;
                float2 bilinear=lerp(1-t,t,float2(offset));
                float w=bilinear.x*bilinear.y;
                gather+=tap*w;
                confidence+=w;
            }
            if(confidence>.05) hist=gather/confidence;
            else confidence=0;
        }
    }
    float3 m1 = 0, m2 = 0;
    float count = 0;
    [unroll] for (int y=-1; y<=1; ++y) {
        [unroll] for (int x=-1; x<=1; ++x) {
            int2 q = clamp(tile+int2(x,y),0,size-1);
            float4 tap = rawTex.Load(int3(q,0));
            if (tap.a < 0 || !MatchingWaterSurface(metadata.Load(int3(q,0)), meta, meta.y)) continue;
            m1 += tap.rgb;
            m2 += tap.rgb*tap.rgb;
            count++;
        }
    }
    float3 mean = m1/max(1,count), sigma = sqrt(max(0,m2/max(1,count)-mean*mean));
    float movement=saturate(length((surfaceUv-currUv)*screenSize)*.11);
    float alpha = lerp(lerp(.40,.85,movement),lerp(.22,.44,movement),confidence);
    float shelter = 1-smoothstep(.008,.022,meta.w);
    // Resolve the subpixel letters over a few frames when stationary.
    // A changed hit or sudden camera movement is fed fresh radiance.
    float laneAlpha=lerp(lerp(.61,.88,movement),lerp(.29,.61,movement),saturate(confidence));
    alpha = lerp(alpha,laneAlpha,shelter);
    output[tile] = float4(lerp(clamp(hist.rgb,mean-1.25*sigma,mean+1.25*sigma), raw.rgb, alpha),
                          lerp(surfaceHist.a,raw.a,.27));
}

[numthreads(8, 8, 1)]
void WaterReflFilterCS(uint3 id : SV_DispatchThreadID) {
    int2 tile = int2(id.xy), size = (int2(screenSize)+1)/2;
    if (any(tile >= size)) return;
    Texture2D<float4> history = ResourceDescriptorHeap[historyCurSlot];
    Texture2D<float4> metadata = ResourceDescriptorHeap[160];
    RWTexture2D<float4> output = ResourceDescriptorHeap[167];
    RWTexture2D<float4> nextMeta = ResourceDescriptorHeap[194];
    float4 meta = metadata.Load(int3(tile,0)), cur = history.Load(int3(tile,0));
    nextMeta[tile] = meta;
    if (cur.a < 0) { output[tile] = cur; return; }
    // A narrow anisotropic lobe along the projected vertical softens grazing
    // specular streaks without melting neighboring colored columns together.
    float shelter = 1-smoothstep(.008,.022,meta.w);
    float rain=saturate(weatherParamsA.y);
    float sx=lerp(1.05,2.50-.72*rain,shelter);
    float sy=lerp(.84,1.06-.50*rain,shelter);
    float4 sum = 0;
    float total = 0;
    [unroll] for (int y=-1; y<=1; ++y) {
        [unroll] for (int x=-1; x<=1; ++x) {
            int2 q = clamp(tile+int2(x,y),0,size-1);
            float4 tap = history.Load(int3(q,0)), m = metadata.Load(int3(q,0));
            if (tap.a < 0 || !MatchingWaterSurface(m,meta,meta.y)) continue;
            float contrast = dot(abs(tap.rgb-cur.rgb),float3(.25,.56,.19))
                           / (.10+dot(tap.rgb+cur.rgb,float3(.25,.56,.19)));
            // Suppress leakage at depth breaks, but let a bright texel
            // radiate into its darker neighbours instead of isolating it.
            float w = exp(-sx*x*x -sy*y*y -(.76-.37*rain)*shelter*contrast
                          -abs(m.y-meta.y)/max(.5,meta.y*.04)
                          -9*abs(m.z-meta.z)-min(1.3,abs(m.x-meta.x)/max(18,meta.x*.7)));
            sum += tap*w;
            total += w;
        }
    }
    // A short, vertically elongated tail on wet, sheltered water.
    // These taps are radiance only. Keep the shadow mask spatially local.
    if(shelter*rain>.05 && total>0) {
        float3 tail=0;
        float tailWeight=0;
        [unroll] for(int signY=-1;signY<=1;signY+=2) {
            int2 q=clamp(tile+int2(0,2*signY),0,size-1);
            float4 tap=history.Load(int3(q,0)), m=metadata.Load(int3(q,0));
            if(tap.a<0 || !MatchingWaterSurface(m,meta,meta.y)) continue;
            float w=.135*shelter*rain*exp(-abs(m.y-meta.y)/max(.5,meta.y*.06)
                                       -min(2.,abs(m.x-meta.x)/max(15,meta.x*.6)));
            tail+=tap.rgb*w;
            tailWeight+=w;
        }
        sum.rgb=(sum.rgb+tail)*(total/(total+tailWeight));
    }
    output[tile] = total>0?sum/total:cur;
}
