#define WW_RAY_LIGHTING_ONLY
#include "Compute/GodRaysCS.hlsl"
#include "Common/Atmosphere.hlsli"
#include "Common/ClusterLights.hlsli"

cbuffer FogPass : register(b1) { uint prevScatter, outScatter, inScatter, historyValid; }

float FogExtinction(float3 p) {
    float mist = exp(-max(p.y, 0.0) / 95.0) * 0.00042;
    if (p.y < 260.0) {
        const float islandH = SampleIslandHeight(p.xz);
        const float inCity = (1.0 - smoothstep(1140.0, 1430.0, abs(p.x))) *
                             (1.0-smoothstep(1150,1490,abs(p.z)));
        const float agl = max(0.0, p.y - max(0.0, islandH));
        const float rainDrift = 0.72 + 0.56 * Noise3(p * 0.022 + float3(time * 0.10, -time * 0.18, 0.0));
        // Drifting humid canyon mist catching local Tyndall spotlight cones while keeping unlit air crisp
        mist += inCity * rainDrift * (0.00065 * exp(-agl / 58.0) + 0.00018 * exp(-agl / 150.0));
    }
    return mist * max(1.0, weatherLightningPos.w);
}

float3 LanternFog(float3 p, float2 uv, float z, float3 ray, bool traceVis) {
    if (rtPhase3Params.z < 1 || z < clusterParams.x || z > clusterParams.y) return 0;
    uint2 xy = min(uint2(uv * float2(16, 9)), uint2(15, 8));
    uint slice = uint(clamp(log(z) * clusterParams.z + clusterParams.w, 0, 23));
    StructuredBuffer<uint2> grid = ResourceDescriptorHeap[189];
    StructuredBuffer<uint> indices = ResourceDescriptorHeap[191];
    StructuredBuffer<SceneLight> lights = ResourceDescriptorHeap[188];
    uint2 list = grid[xy.x + 16 * (xy.y + 9 * slice)];
    float3 sum = 0;
    float bestScore0 = 0.0, bestScore1 = 0.0;
    int bestIdx0 = -1, bestIdx1 = -1;
    [loop] for (uint i = 0; i < list.y; ++i) {
        SceneLight l = lights[indices[list.x + i]];
        const float tw = SceneLightTimeWeight(l.params.x);
        if (tw <= 0.01) continue;
        const int kind = (int)round(l.params.w);
        float3 samplePos = l.position;
        float shapeMask = 1.0;
        if (kind == 1) {
            const float3 sDir = normalize(l.direction);
            const float3 toP = normalize(p - l.position + float3(0, 1e-5, 0));
            const float cosOuter = clamp(l.sizeParam, -0.5, 0.96);
            shapeMask = smoothstep(cosOuter, lerp(cosOuter, 1.0, 0.42), dot(toP, sDir));
            if (shapeMask <= 0.005) continue;
        } else if (kind == 2) {
            shapeMask = smoothstep(-0.20, 0.35, dot(p - l.position, normalize(l.direction)));
            if (shapeMask <= 0.005) continue;
        } else if (kind == 3) {
            const float3 A = l.position - l.direction;
            const float3 AB = 2.0 * l.direction;
            samplePos = A + AB * saturate(dot(p - A, AB) / max(1e-4, dot(AB, AB)));
        }
        float3 delta = samplePos - p;
        float d2 = dot(delta, delta);
        float q = d2 / max(1.0, l.radius * l.radius);
        if (q >= 1.0) continue;
        float fade = saturate(1.0 - q);
        const float3 lDir = delta * rsqrt(max(1e-4, d2));
        const float phase = lerp(0.45, 1.85, MiePhase(dot(ray, -lDir), 0.60));
        const float contrib = l.intensity * tw * fade * fade / (1.0 + d2 * 0.34) * shapeMask * phase;
        if (kind >= 1 && contrib > bestScore0) {
            bestScore1 = bestScore0; bestIdx1 = bestIdx0;
            bestScore0 = contrib; bestIdx0 = int(indices[list.x + i]);
        } else if (kind >= 1 && contrib > bestScore1) {
            bestScore1 = contrib; bestIdx1 = int(indices[list.x + i]);
        }
        sum += l.color * contrib;
    }
    if (traceVis) {
        if (bestIdx0 >= 0 && bestScore0 > 0.04) {
            const SceneLight sl = lights[bestIdx0];
            const float3 toL = sl.position - p;
            const float distL = length(toL);
            if (distL > 1.5 && RayVisibility(p, toL / distL, distL - 0.8, RtMaskProps, 0.4) < 0.5) sum *= 0.22;
        }
        if (bestIdx1 >= 0 && bestScore1 > 0.05) {
            const SceneLight sl = lights[bestIdx1];
            const float3 toL = sl.position - p;
            const float distL = length(toL);
            if (distL > 1.5 && RayVisibility(p, toL / distL, distL - 0.8, RtMaskProps, 0.4) < 0.5) sum *= 0.45;
        }
    }
    return sum * 0.42;
}

void Inject(uint3 id, bool traceVisibility) {
    if (id.y>=90) return;
    float2 uv = (id.xy+0.5)/float2(160,90);
    float jitter = frac(InterleavedNoise(id.xy+id.z*13)+taaParams.w*0.618034);
    float zEnd = FroxelDepth(id.z);
    float zStart = id.z==0 ? 0 : FroxelDepth(id.z-1);
    float z = lerp(zStart,zEnd,jitter);
    float3 v = FrustumVector(uv);
    float3 p = cameraPos+v*z;
    float sigmaT = FogExtinction(p);
    float3 ray = normalize(v);
    float3 source = ambientSkyColor * 0.14 + float3(0.002, 0.004, 0.011);
    if (sigmaT>0.000008) {
        float shadow = LandCloudShade(p);
        if (sunIntensity>0.015 && sunDir.y>0) {
            float visibility = 1;
            if (traceVisibility && dxrEnabled>0.5) visibility = RayVisibility(p,sunDir,600);
            source += sunColor * (sunIntensity*MiePhase(dot(ray,sunDir),0.72)*shadow*visibility);
        }
        if (moonIntensity>0.015 && moonDir.y>0) {
            float visibility = 1;
            if (traceVisibility && dxrEnabled>0.5) visibility = RayVisibility(p,moonDir,460);
            source += float3(0.40,0.56,0.91)*(moonIntensity*MiePhase(dot(ray,moonDir),0.62)*shadow*visibility);
        }
        const float nightGlow = saturate(lighthouseBeamDirAndNightGlow.w * 1.15 + starVisibility * 0.85);
        if (nightGlow > 0.05) {
            const float3 slPos0 = float3(-26.0, 430.0, 440.0);
            const float3 slPos1 = float3(26.0, 430.0, 440.0);
            const float a0 = time * 0.42 + 0.4;
            const float a1 = -time * 0.36 + 2.2;
            const float3 slDir0 = normalize(float3(cos(a0) * 0.65, 0.62, sin(a0) * 0.65));
            const float3 slDir1 = normalize(float3(cos(a1) * 0.68, 0.58, sin(a1) * 0.68));
            const float3 d0 = p - slPos0;
            const float3 d1 = p - slPos1;
            const float l0 = max(1.0, length(d0));
            const float l1 = max(1.0, length(d1));
            const float c0 = smoothstep(0.990, 0.9990, dot(d0 / l0, slDir0));
            const float c1 = smoothstep(0.990, 0.9990, dot(d1 / l1, slDir1));
            source += float3(0.28, 0.88, 1.00) * (nightGlow * c0 * 34.0 * exp(-l0 / 260.0));
            source += float3(0.86, 0.46, 1.00) * (nightGlow * c1 * 30.0 * exp(-l1 / 250.0));
            // Subtle south harbor pier searchlights along the waterway
            const float3 slPos2 = float3(-165.0, 12.0, -334.0);
            const float3 slPos3 = float3( 165.0, 12.0, -334.0);
            const float3 slDir2 = normalize(float3(0.18 + 0.16 * sin(time * 0.35), 0.82, 0.45));
            const float3 slDir3 = normalize(float3(-0.18 + 0.16 * cos(time * 0.31), 0.82, 0.45));
            const float l2 = max(1.0, length(p - slPos2));
            const float l3 = max(1.0, length(p - slPos3));
            const float c2 = smoothstep(0.992, 0.9992, dot((p - slPos2) / l2, slDir2));
            const float c3 = smoothstep(0.992, 0.9992, dot((p - slPos3) / l3, slDir3));
            source += float3(1.00, 0.62, 0.24) * (nightGlow * c2 * 14.0 * exp(-l2 / 220.0));
            source += float3(0.16, 0.92, 1.00) * (nightGlow * c3 * 14.0 * exp(-l3 / 220.0));
        }
        source += .72 * LanternFog(p, uv, z, ray, traceVisibility && dxrEnabled > 0.5);
    }
    if (weatherParamsB.x>0.01) {
        float3 d = p-weatherLightningPos.xyz;
        source += float3(0.76,0.84,1)*weatherParamsB.x*5/(1+0.00004*dot(d,d));
    }
    float4 scatter = float4(source*sigmaT,sigmaT);
    float4 clip = mul(float4(p,1),prevViewProjNoJitter);
    float2 oldUv = clip.xy/max(clip.w,1e-5)*float2(0.5,-0.5)+0.5;
    if (historyValid && clip.w>=froxelParams.x && clip.w<=froxelParams.y && all(oldUv>=0) && all(oldUv<=1)) {
        Texture3D<float4> prev = ResourceDescriptorHeap[prevScatter];
        // Scatter samples represent layer midpoints. Integrated samples represent far faces.
        float slice = min(63,FroxelSlice(clip.w)+0.5);
        scatter = lerp(prev.SampleLevel(linearClamp,float3(oldUv,(slice+0.5)/64),0),scatter,0.14);
    }
    RWTexture3D<float4> current = ResourceDescriptorHeap[outScatter];
    current[id] = scatter;
}
[numthreads(8,8,4)]
void InjectCS(uint3 id : SV_DispatchThreadID) { Inject(id,true); }
// This PSO contains no ray-query instructions and runs on raster-only devices.
[numthreads(8,8,4)]
void InjectRasterCS(uint3 id : SV_DispatchThreadID) { Inject(id,false); }

[numthreads(8,8,1)]
void IntegrateCS(uint3 id : SV_DispatchThreadID) {
    if (id.y>=90) return;
    Texture3D<float4> current = ResourceDescriptorHeap[inScatter];
    RWTexture3D<float4> result = ResourceDescriptorHeap[219];
    float rayScale = length(FrustumVector((id.xy+0.5)/float2(160,90)));
    float3 light = 0;
    float tr = 1, start = 0;
    [loop] for (uint z=0; z<64; ++z) {
        float end = FroxelDepth(z);
        float ds = (end-start)*rayScale;
        float4 fog = current[uint3(id.xy,z)];
        float stepT = exp(-fog.a*ds);
        float integral = fog.a*ds < 0.001 ? ds*(1-0.5*fog.a*ds) : (1-stepT)/max(1e-8,fog.a);
        light += tr*fog.rgb*integral;
        tr *= stepT;
        result[uint3(id.xy,z)] = float4(light,tr);
        start = end;
    }
}
