#include "Common/SharedCB.hlsli"
#include "Common/Noise.hlsli"
#include "Common/WorldField.hlsli"
#include "Common/Atmosphere.hlsli"
#include "Common/Materials.hlsli"
#include "Common/ClusterLights.hlsli"
#include "Common/WaterRefraction.hlsli"
#include "Common/HarborAir.hlsli"

cbuffer OceanDraw : register(b1) {
    uint wakeOceanSlot;
}
SamplerState linearClamp : register(s0);

#include "Common/OceanCascades.hlsli"

float2 WakeUV(float2 worldXZ) {
    return (worldXZ - wakeCenterXZ) / wakeWorldSize + 0.5;
}

float4 OceanWake(float2 uv) {
    Texture2D<float4> wake = ResourceDescriptorHeap[wakeOceanSlot];
    if (any(uv <= 0.0) || any(uv >= 1.0)) return 0.0;
    return wake.SampleLevel(linearClamp, uv, 0.0);
}

// Rotate XZ by 37 degrees for the second irrational-scale spectral octave (zero grid/sine repetition!)
float2 RotateOctave1(float2 xz) {
    const float c = 0.79863551; // cos(37 deg)
    const float s = 0.60181502; // sin(37 deg)
    return float2(c * xz.x - s * xz.y, s * xz.x + c * xz.y);
}

// Transform gradient (dH/du, dH/dv) from rotated octave 1 frame back to world (dH/dx, dH/dz) via R^T
float2 UnrotateOctave1Slope(float2 gradUV) {
    const float c = 0.79863551;
    const float s = 0.60181502;
    return float2(c * gradUV.x + s * gradUV.y, -s * gradUV.x + c * gradUV.y);
}

// The quays are 86 m apart. Fade the incoming sea swell at the mouth
// instead of switching to open-ocean roughness halfway through the city.
float CanalShelter(float2 p) {
    return (1 - smoothstep(43, 52, abs(p.x))) * smoothstep(-1550, -1310, p.y)
           * (1 - smoothstep(210, 222, p.y));
}

struct Water {
    precise float4 clip : SV_Position;
    float3 world : TEXCOORD0;
    float2 restXZ : TEXCOORD1;
    float waveMask : TEXCOORD2;
};

Water VSMain(float3 position : POSITION) {
    Water o;
    const float2 center = floor(cameraPos.xz * 4.0 + 0.5) * 0.25;
    const float2 xz = center + position.xz * 14000.0;
    const float groundHeight = SampleTerrainHeightLinear(xz, linearClamp);
    const float offshore = max(0.0, -groundHeight);
    const float dist = length(xz - cameraPos.xz);
    o.waveMask = smoothstep(.5,6,offshore) * (1-smoothstep(140,850,dist)) * lerp(1, .021, CanalShelter(xz));
    Texture2DArray<float4> disp = ResourceDescriptorHeap[226];
    float3 p = float3(xz.x,.028,xz.y);
    [unroll] for (uint c=0; c<3; ++c) {
        float3 d = disp.SampleLevel(linearWrap,OceanUv(xz,c),0).xyz * o.waveMask;
        p.xz += FromCascade(d.xz,c);
        p.y += d.y;
    }
    o.restXZ = xz;
    // The skimmer still displaces sheltered water at full strength.
    p.y += OceanWake(WakeUV(p.xz)).x;
    o.world = p;
    o.clip = mul(float4(p, 1), viewProj);
    return o;
}

float4 SampleWakeRipple(float2 worldXZ) {
    const float2 uv = WakeUV(worldXZ);
    if (any(uv <= 0.0) || any(uv >= 1.0)) return 0.0;
    const float gap = 1.0 / 512.0;
    const float2 dx = float2(gap, 0), dz = float2(0, gap);
    const float4 center = OceanWake(uv);
    const float2 dh = float2(OceanWake(uv + dx).x - OceanWake(uv - dx).x,
                             OceanWake(uv + dz).x - OceanWake(uv - dz).x);
    return float4(-dh / (2.0 * gap * wakeWorldSize), center.zw);
}

// Refracted daylight caustics in shallow water.
float WaterCaustics(float2 xz) {
    const float2 p1 = xz * 0.62 + float2(time * 0.34, -time * 0.26);
    const float2 p2 = xz * 0.95 + float2(-time * 0.28, time * 0.38);
    const float a = abs(FastNoise2D(p1 + time * float2(0.17, -0.09)) * 2.0 - 1.0);
    const float b = abs(FastNoise2D(p2 + time * float2(-0.13, 0.21) + 4.3) * 2.0 - 1.0);
    const float net = 1.0 - min(a, b);
    return pow(saturate(net), 4.2);
}

// Physically-based GGX normal distribution for crisp glittering sun/moon specular paths
float D_GGX(float ndh, float roughness) {
    const float a = roughness * roughness;
    const float a2 = a * a;
    const float d = ndh * ndh * (a2 - 1.0) + 1.0;
    return a2 / max(1e-5, Pi * d * d);
}

float3 OceanSpectrumDetail(float2 r, float swell, float footprint) {
    Texture2DArray<float4> slopes = ResourceDescriptorHeap[228];
    Texture2DArray<float4> disp = ResourceDescriptorHeap[226];
    float3 result = 0;
    [unroll] for (uint c=0; c<3; ++c) {
        float texel = CascadeLength[c]/256;
        float weight = swell * (1-smoothstep(texel*2, texel*12, footprint));
        float3 uv = OceanUv(r,c);
        result.xy += FromCascade(slopes.SampleLevel(linearWrap,uv,0).xy,c) * weight;
        result.z += disp.SampleLevel(linearWrap,uv,0).w * weight;
    }
    return result;
}

float OceanCapillaryStrength(float2 r, float detailFade, float fineFade) {
    const float breeze = lerp(0.55, 1.0, FastNoise2D(r * 0.07 + time * float2(0.10, -0.06)));
    return (0.018 * detailFade + 0.012 * fineFade) * breeze;
}

[earlydepthstencil]
WaterDepthOutput OceanDepthPS(Water input) {
    const float2 r = input.world.xz;
    const float footprint = max(length(ddx(r)), length(ddy(r)));
    const float detailFade = 1.0 - smoothstep(0.18, 2.8, footprint);
    const float fineFade = 1.0 - smoothstep(0.06, 0.85, footprint);
    const float3 v = normalize(cameraPos - input.world);
    const float inCanal = CanalShelter(r);
    const float2 specSlope = OceanSpectrumDetail(input.restXZ, input.waveMask, footprint).xy;
    // Fine close-up capillary micro-ripple gradient (gated on detailFade)
    float2 capSlope = 0.0;
    if (detailFade > 0.001) {
        const float2 windDrift1 = float2(time * 0.85, time * 0.36);
        const float2 windDrift2 = float2(-time * 0.52, time * 0.94);
        const float2 mid = FastFbm2Grad((r + windDrift1) * 0.42);
        const float2 fine = UnrotateOctave1Slope(FastFbm2Grad(RotateOctave1(r + windDrift2) * 1.35));
        capSlope = -(mid * (0.60 * 0.42) + fine * (0.40 * 1.35)) * OceanCapillaryStrength(r, detailFade, fineFade);
        // Long crests running across the shipping lane. Keep both octaves
        // in world space, and filter the shorter one by projected footprint.
        float2 swell = float2(.015,.118)*r + time*float2(.016,.10);
        float2 chop = float2(.046,.36)*r + time*float2(-.025,-.24);
        float2 drift = FastFbm2Grad(swell)*float2(.00041,.00175)
                     + FastFbm2Grad(chop)*float2(.00051,.0024)*fineFade;
        capSlope = lerp(capSlope,drift*detailFade + capSlope*.017,inCanal);
    }

    // Keep base & spectral wave normals graceful at grazing horizon distances so reflections stay clean!
    const float grazingSmooth = lerp(0.30, 0.85, saturate(v.y * 2.5));
    const float3 baseN = float3(0,1,0);
    float3 n = normalize(baseN +
                         float3(-specSlope.x, 0.0, -specSlope.y) * grazingSmooth +
                         float3(capSlope.x, 0.0, capSlope.y));

    // Long crests run across the canal. Band-limit the shorter rain chop
    // before a half-resolution ray turns a subpixel slope into a broken sign.
    float wavet=.006*weatherParamsA.y*(1-smoothstep(.14,.92,footprint));
    float2 small=r*float2(.66,2.8)+float2(.48,-1.14)*time;
    float2 chop=float2(FastFbm2D(small)-.5,FastFbm2D(small.yx+5.5)-.5);
    float2 riffle=FastFbm2Grad(r*float2(.043,.19)+time*float2(-.036,.29));
    // Short wave packets travel across the reflected signs. Fade their
    // slopes once a half-resolution reflection tile spans a packet.
    float2 crossWind=FastFbm2Grad(float2(.125*r.x+.037*r.y,.48*r.y-.07*r.x)
                               + time*float2(.068,-.47));
    float2 laneSlope=riffle*float2(.00058,.0018)*detailFade
                    +crossWind*float2(.0018,.0049)*(1-smoothstep(.18,1.07,footprint))
                    +chop*float2(.0019,.0031)*(1-smoothstep(.06,.37,footprint));
    n.xz+=lerp(wavet*chop,laneSlope*weatherParamsA.y,inCanal);
    // Once the detailed FFT cascades have filtered out, the strait still
    // carries long wind-driven waves. Limit their angular deflection or a
    // distant facade will break up into a spray of single-pixel lights.
    float bay=(1-inCanal)*starVisibility*smoothstep(270,810,length(cameraPos-input.world))
             *(1-smoothstep(14,56,footprint));
    if (bay>.001) {
        float2 swell=FastFbm2Grad(RotateOctave1(r)*float2(.007,.016)+time*float2(.011,-.074));
        n.xz+=UnrotateOctave1Slope(swell*float2(.0028,.0073))*bay*(.7+.3*weatherParamsA.y);
    }
    // Concentric animated raindrop splash ripples on canal & harbor water
    // Resolve individual rain impacts only when a wavefront spans several
    // pixels. Distant drops alter gloss instead of generating noisy pinpricks.
    const float rainWet = saturate(weatherParamsA.y)*(1-smoothstep(.04,.29,footprint));
    if (rainWet > 0.08 && detailFade > 0.02) {
        const float2 dropGrid = r * 0.72;
        const float2 cell = floor(dropGrid);
        const float2 local = frac(dropGrid) - 0.5;
        const float3 rnd = Hash23(cell);
        const float life = frac(time * (0.95 + rnd.z * 0.65) + rnd.x);
        const float ringDist = length(local - (rnd.xy - 0.5) * 0.24);
        const float frontDist = ringDist - life * 0.34;
        const float ringMask = exp(-abs(frontDist) * 22.0) * (1-smoothstep(.32,.38,ringDist))
                             * smoothstep(0,.12,life)*(1.0 - life)*step(0.45, rnd.z);
        const float2 dirR = (ringDist > 1e-4) ? ((local - (rnd.xy - 0.5) * 0.24) / ringDist) : float2(0, 0);
        n.xz += dirR * (sin(frontDist * 56.0) * ringMask * 0.032 * rainWet * detailFade);
    }

    const float4 wake = SampleWakeRipple(r);
    n.xz += wake.xy * (1.0 - smoothstep(0.35, 1.7, footprint)) * 1.05;
    n = normalize(n);

    // Compand the two small slopes before packing into the 10:10:10:2
    // normal buffer. A linear 10-bit step deflects a distant hit by metres.
    n.xz = sign(n.xz) * sqrt(abs(n.xz));
    float reactive = lerp(.60,.24,inCanal) + .25*saturate(length(specSlope)+length(wake.xy)*2);
    WaterDepthOutput result = {float4(n * .5 + .5, 1.0/3.0), ComputeMotionVector(input.world, input.world),
                               reactive, 0};
    return result;
}

// Raster fallback uses the opaque color/depth pair saved before the water
// prepass. Only the canal needs screen-space geometry. A ray that leaves the
// frustum or misses thin geometry fades back to the local sky and quay lights.
float3 CanalScreenReflection(float3 p, float3 ray, float3 sky) {
    Texture2D<float> depth = ResourceDescriptorHeap[231];
    Texture2D<float4> opaque = ResourceDescriptorHeap[230];
    float4 origin = mul(float4(p,1),viewProj);
    float4 delta = mul(float4(ray,0),viewProj);
    float t = 1.1, prev = 0;
    [loop] for(int i=0; i<22; ++i) {
        float4 clip = origin + delta*t;
        if (clip.w<=0) break;
        float2 uv = clip.xy/clip.w*float2(.5,-.5)+.5;
        if (any(uv<=0) || any(uv>=1)) break;
        float sceneZ = OpticalViewDepth(depth.Load(int3(RenderPixel(uv),0)));
        if(sceneZ < clip.w && sceneZ > origin.w-2) {
            float hi=t, lo=prev;
            [unroll] for (int j=0; j<5; ++j) {
                float mid = .5*(lo+hi);
                float4 q = origin+delta*mid;
                float2 loc = q.xy/q.w*float2(.5,-.5)+.5;
                float d = OpticalViewDepth(depth.Load(int3(RenderPixel(loc),0)));
                if(d < q.w) hi=mid; else lo=mid;
            }
            float4 hit = origin+delta*hi;
            float2 at = hit.xy/hit.w*float2(.5,-.5)+.5;
            float z = OpticalViewDepth(depth.Load(int3(RenderPixel(at),0)));
            float2 margin = min(at,1-at);
            float trust = (1-smoothstep(1.5,5+hi*.027,abs(z-hit.w)))
                        * smoothstep(0,.065,min(margin.x,margin.y)) * (1-smoothstep(190,345,hi));
            float3 c = opaque.SampleLevel(linearClamp,RenderTextureUv(at,1),0).rgb;
            return lerp(sky,min(c,4),trust);
        }
        prev=t;
        t=t*1.245+.72;
    }
    return sky;
}

// Rain broadens the vertical component of the reconstruction footprint.
// A cubic B-spline softens stairs in the reflected lettering; leave some
// interpolating Catmull-Rom weight across adjacent columns of signage.
float4 CanalLighting(float2 pixel, float3 p, float3 ray) {
    Texture2D<float4> lighting = ResourceDescriptorHeap[166];
    int2 last = (int2(screenSize)+1)/2-1;
    float2 pos = pixel*.5-.5;
    int2 base = int2(floor(pos));
    float2 f = frac(pos);
    float2 f2 = f*f, f3 = f*f2;
    float2 a = -.5*f + f2 - .5*f3;
    float2 b = 1 - 2.5*f2 + 1.5*f3;
    float2 c = .5*f + 2*f2 - 1.5*f3;
    float2 d = .5*(f3-f2);
    float4 wx = float4(a.x,b.x,c.x,d.x), wy = float4(a.y,b.y,c.y,d.y);
    float2 wa = (1-3*f+3*f2-f3)/6;
    float2 wb = (4-6*f2+3*f3)/6;
    float2 wc = (1+3*f+3*f2-3*f3)/6;
    float2 wd = f3/6;
    float wet=saturate(weatherParamsA.y);
    wx=lerp(wx,float4(wa.x,wb.x,wc.x,wd.x),.16+.29*wet);
    wy=lerp(wy,float4(wa.y,wb.y,wc.y,wd.y),.29+.34*wet);
    float3 lo = 1e4, hi = 0;
    float4 sum = 0;
    float weights = 0;
    [unroll] for (int y=0; y<4; ++y) {
        [unroll] for (int x=0; x<4; ++x) {
            bool coreX = x==1 || x==2;
            bool coreY = y==1 || y==2;
            if (!coreX && !coreY) continue;
            int2 q = clamp(base + int2(x,y)-1,0,last);
            float4 tap = lighting.Load(int3(q,0));
            if (tap.a<0) continue;
            float w = wx[x]*wy[y];
            sum += tap*w;
            weights += w;
            if (coreX && coreY) {
                lo = min(lo,tap.rgb);
                hi = max(hi,tap.rgb);
            }
        }
    }
    if (weights<.3) return SampleWaterLighting(pixel,p,ray,true);
    return float4(clamp(sum.rgb/weights,lo,hi),saturate(sum.a/weights));
}

float4 ShadeOcean(Water input, bool trace) {
    const float3 p = input.world;
    const float2 r = p.xz;
    const float waterDepth = max(0.0, p.y - SampleTerrainHeightLinear(r, linearClamp));
    const float3 eye = cameraPos - p;
    const float3 v = eye / max(length(eye), 0.001);
    const float footprint = max(length(ddx(r)), length(ddy(r)));
    // Exactly preserve the underlying sky before the 14 km mesh edge.
    [branch] if (dot(eye,eye)>=10000.0*10000.0) return 0;
    Texture2D<float4> sceneNormal = ResourceDescriptorHeap[62];
    float3 n = sceneNormal.Load(int3(input.clip.xy, 0)).rgb * 2.0 - 1.0;
    n.xz *= abs(n.xz);
    n = normalize(n);
    const float fresnel = WaterFresnel(n, v);
    const float inCanalSurf = CanalShelter(r);
    const float3 ray = reflect(-v,n);
    float4 lighting;
    [branch] if(trace && inCanalSurf>.01) lighting = CanalLighting(input.clip.xy,p,ray);
    else lighting = SampleWaterLighting(input.clip.xy,p,ray,trace);
    float3 reflection = lighting.rgb;
    if(!trace && inCanalSurf>.01) {
        float3 reflected = CanalScreenReflection(p,reflect(-v,n),lighting.rgb);
        reflection = lerp(reflection,reflected,inCanalSurf);
    }
    const float direct = lerp(0.50, 1.0, lighting.a);

    // Beer-Lambert optical water depth absorption + refracted sunlit sandy cove seabed & golden caustics!
    const UnderwaterSample bed = SampleUnderwater(input.clip, n, length(eye), waterDepth / max(.32,v.y), linearClamp);
    const float3 transmittance = exp(-bed.thickness * float3(0.34, 0.105, 0.062));
    float3 seabedLit = 0.0;
    if (bed.valid) {
        const float caustic = WaterCaustics(r - n.xz*min(2,bed.thickness)) * exp(-.23*bed.thickness);
        seabedLit = bed.color * (1 + .32*caustic*sunIntensity*lighting.a*(1-smoothstep(.4,2.2,footprint)));
    } else if (waterDepth < 24.0 && transmittance.b > 0.01) {
        const float2 refractXZ = r - n.xz * min(waterDepth * 0.42, 2.2);
        const float sandGrain = FastNoise2D(refractXZ * 1.6 + 3.1);
        const float3 seabedAlbedo = lerp(float3(0.46, 0.40, 0.25), float3(0.68, 0.59, 0.38), sandGrain);
        const float caustic = (footprint < 2.2)
            ? WaterCaustics(refractXZ) * exp(-waterDepth * 0.16) * (1.0 - smoothstep(0.4, 2.2, footprint))
            : 0.0;
        seabedLit = seabedAlbedo * (ambientSkyColor * 0.42 + sunColor * sunIntensity * (0.58 + 1.35 * caustic) * direct +
                                    float3(0.14, 0.24, 0.48) * moonIntensity * 0.35);
    }

    // Beer-Lambert transmission and in-water scatter.
    const float nightFactor = saturate(lighthouseBeamDirAndNightGlow.w * 1.1 + starVisibility * 0.9);
    const float3 shallowScatter = lerp(float3(0.015, 0.34, 0.30), float3(0.001, 0.004, 0.010), nightFactor);
    const float3 midScatter = lerp(float3(0.008, 0.135, 0.265), float3(0.0008, 0.003, 0.008), nightFactor);
    const float3 deepScatter = lerp(float3(0.006, 0.036, 0.130), float3(0.0005, 0.002, 0.006), nightFactor);
    float3 volumeColor = lerp(lerp(shallowScatter, midScatter, smoothstep(0.6, 14.0, waterDepth)),
                              deepScatter, smoothstep(12.0, 44.0, waterDepth));
    const float sunlight = sunIntensity * (0.38 + 0.42 * saturate(dot(sunDir, n)));
    volumeColor *= (ambientSkyColor * 0.38 + sunColor * sunlight * lerp(0.55, 1.0, direct) +
                    float3(0.09, 0.16, 0.34) * (0.25 + moonIntensity * 0.75));

    // Compressed crests scatter sunlight back through the face of the wave.
    const float towardSun = pow(saturate(dot(normalize(float3(-v.x, 0.003, -v.z)),
                                             normalize(float3(sunDir.x, 0.003, sunDir.z)))), 3.0);
    const float swell = input.waveMask;
    const float3 spectrum = OceanSpectrumDetail(input.restXZ, swell, footprint);
    const float combinedCrest = spectrum.z;
    const float crest = smoothstep(.12,.72,combinedCrest)*smoothstep(-.18,.85,p.y);
    volumeColor *= lerp(float3(1,1,1),float3(.62,.76,.83),weatherParamsA.w);
    volumeColor += float3(.014,.23,.17) * (.12 + towardSun*.88) * crest * sunIntensity * direct;

    // Light from the two submerged service strips diffuses underneath
    // bridge shadows, with a short blue falloff toward the canal center.
    if (nightFactor*inCanalSurf>.001) {
        float shore=exp(-max(0,42.4-abs(r.x))*.093);
        float3 quay=lerp(float3(.16,.007,.062),float3(.004,.116,.176),smoothstep(-12,12,r.x));
        float along=.71+.29*FastFbm2D(r*float2(.13,.24)+float2(.11,-.19)*time);
        float3 irradiance=float3(.007,.019,.043)+shore*quay;
        volumeColor+=irradiance*along*nightFactor*inCanalSurf;
    }
    const float3 refracted = lerp(volumeColor, seabedLit, transmittance);

    // Preserve sign color in deep water, reserving the highest intensities
    // for direct lamps and the ship. The shoulder is shared by both paths.
    float power = max(reflection.r,max(reflection.g,reflection.b));
    reflection /= 1 + .30*power*nightFactor*inCanalSurf;
    // Resolve reflected rain glints at shading resolution, after the
    // half-resolution ray filter. Their hue and energy follow the actual
    // reflection, so the bridge shadow remains dark as it passes overhead.
    float wetLane=inCanalSurf*weatherParamsA.y*nightFactor*(1-smoothstep(.24,1.18,footprint));
    if(wetLane>.001) {
        float2 longCrest=FastFbm2Grad(float2(.11*r.x+.027*r.y,.57*r.y-.043*r.x)
                                    +time*float2(-.082,.33));
        float2 fineCrest=FastFbm2Grad(r*float2(.41,1.57)+time*float2(.29,-.61));
        float facets=longCrest.y+.63*fineCrest.y*(1-smoothstep(.09,.44,footprint));
        float crestLight=smoothstep(.19,.86,facets);
        float trough=smoothstep(.04,.66,-facets);
        reflection*=1+wetLane*(.56*crestLight-.36*trough);
    }
    const float reflBlend = saturate(max(fresnel * 1.38, nightFactor * (.39 + .22 * inCanalSurf)));
    float3 color = lerp(refracted, reflection, reflBlend);

    // Crisp physically-based GGX sun & moon specular sparkle path (silky glints, zero blotches!)
    const float specRough = lerp(0.038, 0.145, smoothstep(0.15, 3.5, footprint));
    const float3 sunHalf = normalize(sunDir + v + float3(0, 0.0001, 0));
    const float3 moonHalf = normalize(moonDir + v + float3(0, 0.0001, 0));
    color += EvaluateClusteredLightsWater(p, n, v, max(fresnel, nightFactor * 0.45)) * 0.78;
    const float sunGlint = D_GGX(saturate(dot(n, sunHalf)), specRough) * fresnel * 0.16 +
                           D_GGX(saturate(dot(n, sunHalf)), specRough * 2.6) * fresnel * 0.045;
    const float moonGlint = D_GGX(saturate(dot(n, moonHalf)), specRough * 1.15) * fresnel * 0.18;
    color += (sunColor * min(sunGlint, 16.0) * sunIntensity +
              float3(0.58, 0.74, 1.0) * min(moonGlint, 8.0) * moonIntensity) * direct;

    // Sweeping coastal lighthouse golden light reflection on dusk/night ocean waves!
    color += LighthouseBeaconLight(p, n) * (0.45 + 1.15 * fresnel);

    // Delicate lacy shoreline surf + Jacobian spectral whitecaps + Kelvin flight wake foam
    const float4 wake = SampleWakeRipple(r);
    float foam = 0.0, wakeFoam = 0.0;
    [branch] if (footprint <= 10.5 && (waterDepth <= 3.0 || combinedCrest >= 0.08 || wake.z >= 0.02)) {
        // Recover the fine foam advection from the stored normal. Undo wake displacement
        // and the base/spectral slopes without evaluating the six capillary noise samples again.
        float2 capSlope = 0.0;
        const float detailFade = 1.0 - smoothstep(0.18, 2.8, footprint);
        if (detailFade > 0.001) {
            const float grazing = lerp(0.54, 1.0, saturate(v.y * 2.5));
            const float3 baseN = float3(0,1,0);
            const float2 wakeSlope = wake.xy * (1.0 - smoothstep(0.35, 1.7, footprint)) * 1.05;
            const float along = dot(n.xz, wakeSlope);
            const float len = along + sqrt(saturate(1.0 - dot(wakeSlope, wakeSlope) + along * along));
            const float2 preWakeXZ = n.xz * len - wakeSlope;
            const float fineFade = 1.0 - smoothstep(0.06, 0.85, footprint);
            const float strength = OceanCapillaryStrength(r, detailFade, fineFade);
            capSlope = (preWakeXZ * (baseN.y / max(0.001, n.y * len)) - baseN.xz + spectrum.xy * grazing)
                       / max(0.005, strength);
        }
        const float lace = FastFbm2D(r * 1.15 + capSlope * 0.10 - spectrum.xy * 0.25 + time * float2(0.32, -0.19));
        const float wash = waterDepth + (lace - 0.5) * 1.15 + 0.14 * sin(dot(r, float2(0.24, -0.28)) + time * 1.85);
        const float shore = (1.0 - smoothstep(1.25, 2.5, waterDepth)) *
                            (1.0 - smoothstep(0.10, 0.36, abs(wash - 0.28 - 0.62 * lace))) *
                            (0.25 + 0.75 * smoothstep(0.35, 0.70, lace));
        const float caps = smoothstep(.29,.68,combinedCrest + (lace-.5)*.12) *
                           smoothstep(.47,.78,lace) * smoothstep(-.28,.56,p.y) * smoothstep(0.30, 0.65, swell);
        foam = saturate((shore + caps) * (1.0 - smoothstep(1.4, 10.5, footprint)));
        if (footprint < 1.9 && (wake.z > 0.0 || wake.w > 0.0)) {
            const float shear = smoothstep(0.08, 0.30, length(wake.xy));
            const float filaments = FastNoise2D(r * float2(3.2, 3.8) + capSlope * 0.12 + time * float2(-0.39, 0.27));
            const float whitewaterDensity = wake.z * 1.38 + wake.w * 0.12 + shear * wake.z * 0.35;
            const float breakup = lerp(0.24, 0.96, smoothstep(0.18, 0.74, 0.5 * (lace + filaments)));
            wakeFoam = smoothstep(0.18, 0.88, whitewaterDensity) * breakup *
                                   (1.0 - smoothstep(0.5, 1.9, footprint));
        }
    }

    const float3 foamLit = float3(0.84, 0.91, 0.92) * (ambientSkyColor * 0.42 + sunColor * sunlight * lerp(0.56, 1.0, direct) +
                                                       float3(0.16, 0.25, 0.48) * moonIntensity * 0.45);
    color = lerp(color, foamLit + reflection * 0.16, foam * 0.86);
    color = lerp(color, foamLit * 1.10 + min(reflection, 0.85) * 0.16, wakeFoam * 0.88);

    // Near-hull lights.
    const float3 lantern = witchLanternPos - p;
    const float lanternDist = length(lantern);
    const float3 lanternHalf = normalize(lantern / max(0.001, lanternDist) + v + float3(0, 0.0001, 0));
    const float wick = D_GGX(saturate(dot(n, lanternHalf)), 0.18) * 0.085;
    color += float3(1.0, 0.48, 0.14) * min(wick, 3.2) * witchLanternIntensity *
             (1.0 - smoothstep(9.0, 40.0, lanternDist)) / (1.0 + 0.16 * lanternDist * lanternDist);

    const float alpha = waterDepth <= 0.035 ? 0.0 : lerp(smoothstep(0.035, 0.95, waterDepth), 1.0, max(foam, wakeFoam) * 0.55);
    // The water PSO uses SRC_ALPHA / INV_SRC_ALPHA. Fade to the actual
    // SkyPS + cloud composite already in the HDR target, avoiding a second
    // evaluation of the sky or a second fog layer on the horizon.
    const float2 range = lerp(float2(2400,10000),float2(1150,4800),saturate(starVisibility));
    const float offshoreVisibility = 1 - smoothstep(range.x,range.y,length(eye));
    color = ApplyAerialPerspective(color,p);
    // Match the atmospheric layer on both sides of the waterline. Sky
    // misses in the reflection pass see the astronomical sky alone. Add
    // reflected harbour skyglow below the haze, leaving room for the
    // silhouettes of the quays, the moving wave field and the brighter hits.
    if (starVisibility>.001) {
        float dist=length(eye);
        float openWater=(1-inCanalSurf)*starVisibility;
        if(openWater>.001) {
            float horizon=1-smoothstep(.14,.62,abs(ray.y));
            float3 sky=HarborSkyglow(ray);
            float folds=FastFbm2D(RotateOctave1(r)*float2(.004,.013)+time*float2(-.009,.068));
            float surface=.26+.42*folds+.18*saturate(n.z*75+.5);
            float veil=openWater*(.12+.34*horizon)*(.57+.43*smoothstep(100,1080,dist));
            color=lerp(color,sky*surface,veil);
        }
        float channelAir=lerp(.16,.66,smoothstep(115,590,dist));
        float bayAir=lerp(.20,.69,smoothstep(180,1900,dist));
        color=lerp(color,HarborMist(color,p),lerp(bayAir,channelAir,inCanalSurf));
    }
    return float4(color*bed.cloudLayer.a + bed.cloudLayer.rgb, alpha * offshoreVisibility);
}

[earlydepthstencil]
float4 PSMain(Water input) : SV_Target0 { return ShadeOcean(input, true); }
[earlydepthstencil]
float4 RasterPS(Water input) : SV_Target0 { return ShadeOcean(input, false); }
