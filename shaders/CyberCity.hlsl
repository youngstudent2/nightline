#include "Common/SharedCB.hlsli"
#include "Common/Noise.hlsli"
#include "Common/Atmosphere.hlsli"
#include "Common/WindowBays.hlsli"
#include "Common/HarborAir.hlsli"
#include "Common/SkimmerCoat.hlsli"
#include "Common/Materials.hlsli"
#include "Common/ClusterLights.hlsli"
#include "Common/DdgiSample.hlsli"
#include "Common/RtLightSample.hlsli"

SamplerState linearClamp : register(s0);

cbuffer CityDraw : register(b1) {
    uint cityMeshIndex;
}

struct CityVSIn {
    uint instance : SV_InstanceID;
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
    float4 color    : COLOR0;
    float4 extra    : TEXCOORD1; // roughness, metallic, emissiveStrength, cyberMatTag
};

struct CityVSOut {
    precise float4 clip   : SV_Position;
    float3 world          : TEXCOORD0;
    float3 normal         : TEXCOORD1;
    float2 uv             : TEXCOORD2;
    float4 color          : COLOR0;
    float4 extra          : TEXCOORD3;
    float3 previous       : TEXCOORD4;
};

#include "Common/Traffic.hlsli"
#include "Common/StreetLight.hlsli"
#include "Common/StallLight.hlsli"
#include "Common/EveningWalk.hlsli"
#include "Common/SkyFerries.hlsli"
#include "Common/Matsuri.hlsli"

CityVSOut VSMain(CityVSIn input) {
    CityVSOut o;
    float3 p = input.position;
    o.world = p;
    o.previous = p;
    o.normal = input.normal;
    o.uv = input.uv;
    o.color = input.color;
    o.extra = input.extra;
    int tag = (int)input.extra.w;
    bool hidden = false;
    if (tag>=70 && tag<=72) {
        const bool echo=input.instance==1u;
        float3 x=echo?paceRight.xyz:witchHeadRight.xyz;
        float3 z=echo?paceForward.xyz:witchHeadForward.xyz;
        float3 oldX=echo?lastPaceRight.xyz:previousRight.xyz;
        float3 oldZ=echo?lastPaceForward.xyz:previousForward.xyz;
        const float3x3 pose=float3x3(x,cross(z,x),z);
        const float3x3 oldPose=float3x3(oldX,cross(oldZ,oldX),oldZ);
        o.normal = mul(input.normal,pose);
        o.world = (echo?pacePosition.xyz:witchPos) + mul(p,pose);
        o.previous = (echo?lastPacePosition.xyz:prevWitchPos.xyz) + mul(p,oldPose);
        hidden = echo ? pacePosition.w<.001 : witchHeadUp.w>.5;
        if(echo) o.extra.w=82;
    } else if(tag==80) {
        const uint idx=min(input.instance,2u);
        float3 z=gateNormals[idx].xyz;
        float3 x=normalize(cross(float3(0,1,0),z));
        float3x3 axes=float3x3(x,cross(z,x),z);
        o.normal=mul(input.normal,axes);
        o.world=gateOrigins[idx].xyz+mul(p,axes);
        o.previous=o.world;
        o.uv.x=raceInfo.x+float(idx);
    } else if(tag==83) {
        // The last section before a turn remains visible after crossing its
        // entry gate. Both instances evaluate the same world-space curve.
        uint i=min(input.instance,2u);
        uint before=(i>0u)?i-1u:0u;
        float3 a=i>0u ? gateOrigins[before].xyz : approachOrigin.xyz;
        float3 b=gateOrigins[i].xyz;
        float3 entry=i>0u ? gateNormals[before].xyz : approachForward.xyz;
        float3 exit=gateNormals[i].xyz;
        float len=length(b-a);
        float angular=1-dot(entry,exit);
        float u=input.uv.x;
        float3 off=(normalize(entry+exit)-exit)*min(33,len*.26);
        float3 axis=normalize(b-a+off*3*(1-u)*(1-3*u));
        float3 x=normalize(cross(float3(0,1,0),axis));
        float3 y=cross(axis,x);
        float3 location=lerp(a,b,u)+off*(3*u*(1-u)*(1-u))-float3(0,4.2,0);
        float travel=length(witchPos-location);
        float fade=smoothstep(19,46,travel)*(1-smoothstep(185,312,travel));
        float bend=smoothstep(.024,.114,angular);
        // These markers describe the exit, not the approach. Dissolve them
        // once the gate plane passes, before they sweep back over the hull.
        // Suppress vanes that project on top of a distant ring or each other.
        float approachDistance=length(nextGate.xyz-witchPos);
        float plane=dot(nextGate.xyz-witchPos,gateNormals[0].xyz);
        fade*=smoothstep(3,31,plane)*(1-smoothstep(106,205,approachDistance));
        fade*=smoothstep(.04,.17,u)*(1-smoothstep(.54,.76,u));
        float3 ray=normalize(location-cameraPos);
        float3 startRay=normalize(a-cameraPos);
        float3 endRay=normalize(b-cameraPos);
        float clearA=length(cross(ray,startRay))*length(a-cameraPos);
        float clearB=length(cross(ray,endRay))*length(b-cameraPos);
        fade*=smoothstep(18,29,min(clearA,clearB));
        fade*=smoothstep(.11,.34,length(cross(ray,axis)));
        float s=fade*bend*lerp(.55,1.26,smoothstep(37,235,travel));
        // Lift the leading edge of each vane towards the viewer. Keep a
        // readable projected thickness even when we look along the course.
        p.y=p.y*2.5+p.z*.34;
        float3x3 axes=float3x3(x,y,axis);
        o.normal=mul(input.normal,axes);
        o.world=location+mul(p,axes)*s;
        o.previous=o.world;
        o.uv=float2(u*len,fade);
        hidden=i!=1 || hudParams.x<.1 || s<.10;
    } else if(tag==87) {
        o.extra.xyz=input.position;
        o.color.a=input.color.a+.015625+min(7.7,input.extra.z)/8;
    } else if(tag==86) {
        FloatPose(input,o,hidden);
    } else if(tag==85) {
        SkyFerryPose(input,o,hidden);
    } else if(tag==84) {
        EveningWalkPose(input,o,hidden);
    } else if(tag==81) {
        o.normal = TaxiNormal(input.normal,input.uv);
        o.world = Taxi(p,input.uv,time);
        o.previous = Taxi(p,input.uv,upscaleParams.w);
    }
    o.clip = hidden ? float4(0,0,-1,1) : mul(float4(o.world, 1.0), viewProj);
    return o;
}

CityVSOut DepthVS(CityVSIn input) {
    return VSMain(input);
}

struct CityDepthOutput {
    float4 normalClass  : SV_Target0;
    float2 velocity     : SV_Target1;
    float2 roughReflect : SV_Target2;
};

CityDepthOutput DepthPS(CityVSOut input, bool front : SV_IsFrontFace) {
    const float3 n = normalize(dot(input.normal, cameraPos - input.world) < 0 ? -input.normal : input.normal);
    const int tag = (int)round(input.extra.w);
    if (tag==82) {
        float coverage=pacePosition.w*(.39+.52*pow(1-abs(dot(n,normalize(input.world-cameraPos))),2));
        const float jitter=frac(52.982*frac(dot(floor(input.clip.xy),float2(.06711056,.00583715))));
        clip(coverage-jitter);
    }
    float effR = clamp(input.extra.x, 0.05, 0.96);
    float reflW = 0.0;
    if (tag == 2) {
        const float puddleNoise = FastFbm2D(input.world.xz * 0.045 + float2(7.1, 3.9));
        const float puddle = smoothstep(0.45, 0.68, puddleNoise);
        const float wet = max(0.35, weatherParamsA.x);
        effR = lerp(0.32, 0.045, puddle * wet);
        reflW = lerp(0.40, 0.96, puddle * wet);
    } else if (tag == 3) {
        effR = 0.055;
        reflW = 0.92;
    } else if (tag == 5) {
        effR = lerp(0.18, 0.085, weatherParamsA.x * 0.65);
        reflW = 0.72;
    } else if (tag == 1) {
        effR = clamp(input.extra.x, 0.10, 0.42);
        reflW = 0.68;
    } else if (tag == 0 && n.y > 0.70 && weatherParamsA.x > 0.10) {
        effR = lerp(0.48, 0.18, weatherParamsA.x);
        reflW = 0.45;
    }

    if (tag==70 || tag==71) reflW = tag==71 ? 0.95 : 0.7;
    CityDepthOutput o;
    o.normalClass = float4(n * 0.5 + 0.5, 1.0 / 3.0);
    o.velocity = ComputeMotionVector(input.world, input.previous);
    o.roughReflect = float2(effR, reflW);
    return o;
}

// Cook-Torrance GGX helpers
float DistributionGGX(float ndh, float roughness) {
    const float a = max(0.03, roughness * roughness);
    const float a2 = a * a;
    const float d = ndh * ndh * (a2 - 1.0) + 1.0;
    return a2 / max(1e-5, Pi * d * d);
}

float GeometrySchlickGGX(float ndv, float k) {
    return ndv / max(1e-5, ndv * (1.0 - k) + k);
}

float GeometrySmith(float ndv, float ndl, float roughness) {
    const float r = roughness + 1.0;
    const float k = (r * r) * 0.125;
    return GeometrySchlickGGX(ndv, k) * GeometrySchlickGGX(ndl, k);
}

float3 FresnelSchlick(float cosTheta, float3 F0) {
    return F0 + (1.0 - F0) * pow(saturate(1.0 - cosTheta), 5.0);
}

float3 EvalBrdfDirect(float3 n, float3 v, float3 l, float3 lightColor, float3 albedo, float roughness, float metallic) {
    const float ndl = saturate(dot(n, l));
    if (ndl <= 0.001) return 0.0;
    const float ndv = max(0.02, saturate(dot(n, v)));
    const float3 h = normalize(l + v);
    const float ndh = saturate(dot(n, h));
    const float3 F0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
    const float  NDF = DistributionGGX(ndh, roughness);
    const float  G   = GeometrySmith(ndv, ndl, roughness);
    const float3 F   = FresnelSchlick(saturate(dot(h, v)), F0);
    const float3 spec = (NDF * G * F) / max(0.001, 4.0 * ndv * ndl);
    const float3 kD = (1.0 - F) * (1.0 - metallic);
    return (kD * albedo / Pi + spec) * lightColor * ndl;
}

// Suite-coherent 12-room Interior Mapping for cyberpunk glass facades (tag == 3)
float3 EvalInteriorMappingWindow(float3 worldPos, float3 n, float3 v, float3 baseTint, float nightGlow,
                                 float2 ddxUv, float2 ddyUv, float2 facadeUv,
                                 out float outRoughness, out float3 outSpecTint, inout float3 bumpNormal) {
    // Glass roof / horizontal skylights skip wall interior projection
    if (abs(n.y) > 0.92) {
        outRoughness = 0.08;
        outSpecTint = baseTint * 0.25 + float3(0.06, 0.08, 0.11);
        return baseTint * 0.03;
    }

    const float3 roomRight = normalize(cross(n, float3(0.0, 1.0, 0.0)));
    const float3 roomUp    = normalize(cross(roomRight, n));

    const WindowBay bay=Bays(worldPos,n,roomRight,baseTint);
    const float wx=bay.grid.x,wy=bay.grid.y;
    const float2 local = frac(float2(wx, wy));

    // Crisp anodized dark titanium mullions
    const float edgeX = min(local.x, 1.0 - local.x);
    const float edgeY = min(local.y, 1.0 - local.y);
    if (edgeX < bay.border.x || edgeY < bay.border.y) {
        outRoughness = 0.24;
        outSpecTint = float3(0.035, 0.040, 0.052);
        return float3(0.012, 0.016, 0.024);
    }

    // Rain-streaked glass curtain-wall normal perturbation from layer 3
    Texture2DArray<float4> normalArr = ResourceDescriptorHeap[267];
    const float2 glassNormalRG = normalArr.SampleGrad(anisoWrap, float3(facadeUv, 3.0), ddxUv, ddyUv).rg;
    const float3 tGlassN = MatSampleNormalBC5(glassNormalRG);
    bumpNormal = normalize(n + (roomRight * tGlassN.x + roomUp * tGlassN.y) * 0.16);

    const float3 rnd=bay.suiteLight;
    // Perspective Interior Mapping ray into [-1, 1]^3 aligned with build_textures.py
    const float2 glassUv=bay.uv;
    float3 p = float3(glassUv.x * 2.0 - 1.0, glassUv.y * 2.0 - 1.0, -1.0);
    float3 r = float3(dot(-v, roomRight), dot(-v, roomUp), dot(-v, -n));
    r.z = max(0.08, r.z * 1.35);

    const float tx = (r.x >  1e-4) ? ( 1.0 - p.x) / r.x : ((r.x < -1e-4) ? (-1.0 - p.x) / r.x : 1e6);
    const float ty = (r.y >  1e-4) ? ( 1.0 - p.y) / r.y : ((r.y < -1e-4) ? (-1.0 - p.y) / r.y : 1e6);
    const float tz = (2.0) / r.z;
    const float hitT = min(tz, min(tx, ty));
    const float3 hit = p + r * hitT;

    const float2 roomUv = saturate(float2(
        0.5 + hit.x / (3.0 + hit.z),
        0.5 - hit.y / (3.0 + hit.z)
    ));

    // Lit probability + tower temperature bias (warm wafuu suites vs cool cyber labs)
    const float3 floorBias=bay.floorLight;
    const float litProb = lerp(0.14, 0.39, nightGlow)*lerp(.51,1.43,floorBias.x);
    const bool isLit = rnd.x < litProb;
    const bool warmTower=bay.warm;
    static const uint kWarmSlices[5] = {0, 1, 2, 6, 7};
    static const uint kCoolSlices[5] = {3, 4, 5, 8, 9};
    uint slice = 10u + (rnd.y > 0.5 ? 1u : 0u);
    if (isLit) {
        const uint idx = min(4u, (uint)floor(rnd.y * 5.0));
        slice = warmTower ? kWarmSlices[idx] : kCoolSlices[idx];
    }

    Texture2DArray<float4> interiorArr = ResourceDescriptorHeap[284];
    const float3 roomCol = interiorArr.SampleLevel(linearClamp, float3(roomUv, float(slice)), 0.0).rgb;

    float range=length(worldPos-cameraPos);
    const float emitGain=isLit ? BayGain(bay,nightGlow,range):.19;
    // Fade small interior details before they alias across a distant block.
    float haze=smoothstep(415,1720,range);
    float3 temper=warmTower ? float3(1,.74,.42):float3(.42,.74,1);
    float3 interior=lerp(roomCol*emitGain,temper*.104,haze*.41);
    outRoughness = lerp(0.048, 0.09, weatherParamsA.x * 0.35);
    outSpecTint = baseTint * 0.22 + float3(0.05, 0.07, 0.11);
    return interior+baseTint*.02;
}

float SampleCityPbrLayer(uint layer, float2 uv, float2 ddxUv, float2 ddyUv, float normalStrength,
                         inout float3 n, float3 tangent, float3 bitangent,
                         inout float3 albedo, inout float roughness, inout float metallic) {
    Texture2DArray<float4> albedoArr = ResourceDescriptorHeap[55];
    Texture2DArray<float4> normalArr = ResourceDescriptorHeap[267];
    Texture2DArray<float4> rmahArr   = ResourceDescriptorHeap[268];

    const float3 texAlbedo = albedoArr.SampleGrad(anisoWrap, float3(uv, float(layer)), ddxUv, ddyUv).rgb;
    const float2 texNormal = normalArr.SampleGrad(anisoWrap, float3(uv, float(layer)), ddxUv, ddyUv).rg;
    const float4 texRmah   = rmahArr.SampleGrad(anisoWrap, float3(uv, float(layer)), ddxUv, ddyUv);

    const float3 tNorm = MatSampleNormalBC5(texNormal);
    n = normalize(n + (tangent * tNorm.x + bitangent * tNorm.y) * normalStrength);

    // Blend material trim color detail while preserving vertex/material hue contrast (e.g. gold_trim vs dark titanium)
    const float ao = lerp(0.55, 1.0, texRmah.b);
    albedo = saturate(lerp(texAlbedo, albedo * (0.55 + 1.10 * texAlbedo), 0.68)) * ao;
    roughness = clamp(lerp(roughness, texRmah.r, 0.62), 0.04, 0.96);
    metallic  = clamp(lerp(metallic,  texRmah.g, 0.40), 0.00, 0.98);
    return texRmah.a;
}

float4 ShadeCity(CityVSOut input, bool front, bool trace) {
    float3 n = normalize(dot(input.normal, cameraPos - input.world) < 0 ? -input.normal : input.normal);
    const float3 v = normalize(cameraPos - input.world);
    const float3 dpdx = ddx(input.world);
    const float3 dpdy = ddy(input.world);
    const float2 texUv = input.uv;
    const float2 ddxUv = ddx(texUv);
    const float2 ddyUv = ddy(texUv);

    const float3 upAxis = abs(n.y) > 0.92 ? float3(0.0, 0.0, 1.0) : float3(0.0, 1.0, 0.0);
    const float3 tangent = normalize(cross(upAxis, n));
    const float3 bitangent = normalize(cross(n, tangent));

    float3 albedo = input.color.rgb;
    float roughness = clamp(input.extra.x, 0.04, 0.96);
    float metallic = saturate(input.extra.y);
    const float emitStrength = max(0.0, input.extra.z);
    const int tag = (int)round(input.extra.w);
    const float nightGlow = saturate(lighthouseBeamDirAndNightGlow.w * 1.15 + starVisibility * 0.85);
    float3 emissive = 0.0;
    float specularBoost = 0.0;

    if (tag == 0) {
        // Unified island granite pavers / raised city blocks + rain wetness
        SampleCityPbrLayer(0u, texUv * 0.55, ddxUv * 0.55, ddyUv * 0.55, 0.72, n, tangent, bitangent, albedo, roughness, metallic);
        const float stain = FastFbm2D(input.world.xz * 0.055 + input.world.y * 0.035);
        albedo = albedo * lerp(0.88, 1.24, stain) + float3(0.028, 0.034, 0.045);
        if (n.y > 0.72) {
            const float2 paver = frac(input.world.xz * 0.25);
            const float seam = smoothstep(0.02, 0.06, min(min(paver.x, 1.0 - paver.x), min(paver.y, 1.0 - paver.y)));
            albedo *= lerp(0.72, 1.06, seam);
        }

        if(n.y<.48 || input.world.y>=43) WetnessAndRipples(input.world,n,albedo,roughness,specularBoost);
    } else if (tag == 1) {
        // Anodized titanium / steel trim sheet + subtle gold hue preservation
        metallic = max(metallic, 0.82);
        SampleCityPbrLayer(1u, texUv * 0.65, ddxUv * 0.65, ddyUv * 0.65, 0.58, n, tangent, bitangent, albedo, roughness, metallic);
        roughness = clamp(roughness, 0.10, 0.46);
    } else if (tag == 2) {
        // Wet cyber asphalt road network + mirror rain puddles + painted lane readability
        SampleCityPbrLayer(2u, texUv * 0.50, ddxUv * 0.50, ddyUv * 0.50, 0.52, n, tangent, bitangent, albedo, roughness, metallic);
        const float puddleNoise = FastFbm2D(input.world.xz * 0.045 + float2(7.1, 3.9));
        const float puddle = smoothstep(0.45, 0.68, puddleNoise);
        albedo = albedo * lerp(1.22, 0.78, puddle) + float3(0.015, 0.020, 0.030);
        roughness = lerp(roughness, 0.042, puddle * max(0.35, weatherParamsA.x));

    } else if (tag == 3) {
        // Suite-coherent 12-room Interior Mapping glass facade
        float3 glassTint = albedo;
        emissive = EvalInteriorMappingWindow(input.world, n, v, albedo, nightGlow, ddxUv, ddyUv, texUv,
                                             roughness, glassTint, n);
        albedo = glassTint;
        metallic = 0.06;
    } else if (tag == 4) {
        // Wafuu kawara roof tiles & rain-darkened cedar wood PBR trim
        SampleCityPbrLayer(4u, texUv * 0.75, ddxUv * 0.75, ddyUv * 0.75, 0.78, n, tangent, bitangent, albedo, roughness, metallic);
        if (n.y > 0.35) {
            roughness = lerp(roughness, 0.22, weatherParamsA.x * 0.75);
        }
    } else if (tag == 5) {
        // Lacquered vermilion urushi trim sheet + wet rain gloss
        SampleCityPbrLayer(5u, texUv * 0.60, ddxUv * 0.60, ddyUv * 0.60, 0.42, n, tangent, bitangent, albedo, roughness, metallic);
        roughness = lerp(roughness, 0.085, weatherParamsA.x * 0.65);
        specularBoost = max(specularBoost, 0.28);
    } else if (tag==32) {
        // Rain-slick leaves and illuminated petals. A softer back light
        // through thin foliage keeps dark green distinct from asphalt.
        float leaf=smoothstep(.4,.85,emitStrength);
        float petal=smoothstep(1.35,1.83,emitStrength);
        float rim=pow(1-saturate(abs(dot(n,v))),2.53);
        float veins=FastFbm3D(input.world*float3(13,26,13));
        float dew=saturate(.53*weatherParamsA.x+.62*veins);
        float3 sideLight=lerp(float3(.043,.26,.38),float3(.71,.14,.031),.5+.5*sin(input.world.x*.23+input.world.z*.091));
        albedo*=.66+.72*veins;
        emissive=albedo*(.065+leaf*(.31+.12*saturate(n.y)+petal*.59))+
            leaf*(sideLight*rim*.22+dew*.012);
        roughness=lerp(.58,.14,dew*leaf);
        metallic=.011;
    } else if (tag == 30) {
        // Partly worn thermoplastic lifted off the wet asphalt.
        float grain=FastFbm2D(input.world.xz*3.42);
        float intact=smoothstep(.21,.48,grain);
        albedo*=lerp(.19,.83,intact);
        emissive=albedo*emitStrength;

    } else if (tag == 31) {
        float go=abs(frac(time/6.5+(emitStrength>=3?1:.5))-.5);
        float lens=fmod(emitStrength,3);
        float phase=lens<.5 ? 1-smoothstep(.17,.20,go):
            lens<1.5 ? smoothstep(.22,.25,go):
            smoothstep(.17,.195,go)*(1-smoothstep(.22,.24,go));
        float bulb=1-smoothstep(.187,.230,length(texUv-.245));
        emissive=albedo*bulb*(phase*3.53+.036);
        albedo*=.053;
    } else if (tag == 29) {
        // Restaurant window. Trace into a shallow room behind the front
        // panes for the slatted ceiling, dark stools and a stocked back bar.
        float2 slope=float2(dot(v,tangent),-v.y)/max(.26,abs(dot(n,v)));
        float2 bayOrigin=input.world.xz+tangent.xz*texUv.x;
        float3 interiorStyle=Hash23(floor(abs(bayOrigin)+.11));
        float2 back=texUv-slope*(1.22+.52*interiorStyle.y);
        float2 mid=texUv-slope*.61;
        float shelf=frac(back.y*1.55);
        float2 item=float2(back.x*6.8,floor(back.y*1.55));
        float3 stock=Hash23(floor(item)+floor(input.world.y*.045));
        float bottle=(1-smoothstep(.27,.38,abs(frac(item.x)-.5)))*step(.13,shelf)*step(shelf,.27+.58*stock.y);
        float seat=step(2.22,mid.y)*(1-smoothstep(.20,.25,abs(frac(mid.x*.68)-.5)));
        float louvre=step(texUv.y,.59)*step(.57,frac(texUv.y*7.9));
        float lamp=exp2(-38*pow(abs(frac((texUv.x-.31*slope.x)*.45)-.5),2)-
                         7*pow(abs(texUv.y-.27*slope.y-.65),2));
        float resolvable=1-smoothstep(.11,.47,max(length(ddxUv),length(ddyUv)));
        float glow=.139+.18*step(shelf,.18);
        // Warm light leaks through bamboo shades in the dining rooms. Other
        // windows face a low bar or a string of illuminated booths.
        float booth=frac(.45*mid.x);
        float boothBack=(1-smoothstep(.36,.43,abs(booth-.5)))*smoothstep(1.69,1.91,mid.y);
        if(interiorStyle.x<.35) {
            louvre=smoothstep(.48,.61,frac(mid.y*6.7))*step(mid.y,.81+interiorStyle.z);
            bottle=0;
            seat=boothBack;
            glow+=.12*exp2(-2.95*abs(mid.y-1.26));
        } else if(interiorStyle.x<.69) {
            float shade=smoothstep(.44,.49,frac(.48*mid.x));
            louvre=max(louvre,.64*shade);
            bottle*=smoothstep(.84,1.33,mid.y);
        }
        float depthFade=.38+.62*smoothstep(.06,.65,abs(dot(n,v)));
        lamp*=.32+.79*interiorStyle.z;
        glow*=.71+.38*interiorStyle.y;
        float3 indirect=lerp(albedo*glow,.075*stock,bottle);
        indirect=lerp(indirect,albedo*.027,seat);
        indirect*=1-.76*louvre;
        emissive=lerp(.17*albedo,indirect,resolvable)*emitStrength;
        emissive+=float3(1,.47,.16)*lamp*1.34;
        emissive*=lerp(.4,1,nightGlow)*depthFade;
        albedo*=.063;
        roughness=.133;
        metallic=.10;
    } else if (tag == 28) {
        Texture2D<float4> market = ResourceDescriptorHeap[316];
        float3 art=market.SampleGrad(anisoWrap,texUv,ddxUv*.80,ddyUv*.80).rgb;
        const float screenHeight=length(cameraPos-input.world);
        float coverage=1-smoothstep(330,1300,screenHeight);
        float wide=1-step(.25,texUv.y);
        // The enamel trim surrounds a diffuse print with a recessed luminous
        // backing. Avoid glowing white silhouettes at a grazing angle.
        float shade=lerp(.79,1,smoothstep(.04,.38,abs(dot(n,v))));
        albedo=art*.12;
        roughness=.28;
        metallic=.03;
        emissive=art*shade*clamp(emitStrength*.85,.65,2.2)*lerp(.65,1.45,nightGlow)*
                 (.46+.54*coverage)*(.90+wide*.14);
    } else if (tag == 6 || tag == 7 || tag == 8) {
        // Calibrated HDR neon strips (6), sampled 4x4 billboard plates (7), and holographic billboards (8)
        if (tag == 7 || tag == 8) {
            Texture2D<float4> billboardAtlas = ResourceDescriptorHeap[61];
            const float4 bbTex = billboardAtlas.SampleGrad(anisoWrap, texUv, ddxUv*.72, ddyUv*.72);
            float3 bbCol = bbTex.rgb * lerp(float3(1.0, 1.0, 1.0), albedo, 0.32);
            if (tag == 7) {
                const float scan = 0.92 + 0.08 * sin(texUv.y * 920.0 - time * 5.0);
                const float subpixel = 0.95 + 0.05 * sin(texUv.x * 1400.0);
                bbCol *= scan * subpixel;
            } else {
                const float holoScan = 0.74 + 0.26 * sin(input.world.y * 3.8 - time * 4.5);
                const float rim = pow(1.0 - abs(dot(n, v)), 1.6);
                bbCol *= holoScan * (0.80 + 0.55 * rim);
            }
            const float glowScale = clamp(max(1.2, emitStrength) * 0.72, 1.1, 3.6) * lerp(0.55, 1.25, nightGlow);
            albedo = bbCol * 0.22;
            float edge = smoothstep(.19,.51,abs(input.clip.x*invScreenSize.x-.5));
            emissive = bbCol * glowScale * (1-.32*edge);
        } else {
            const float glowScale = clamp(emitStrength * 0.78, 0.32, 3.8) * lerp(0.55, 1.25, nightGlow);
            emissive = albedo * glowScale;
            if (emitStrength < 1.15 && abs(n.y) < 0.45) {
                const float2 kUv = frac(float2(dot(input.world.xz, tangent.xz), input.world.y) * float2(1.15, 1.35));
                const float kFrame = smoothstep(0.06, 0.11, min(min(kUv.x, 1.0 - kUv.x), min(kUv.y, 1.0 - kUv.y)));
                if(input.world.y<8.5 && cameraPos.y<95) {
                    // Show the counter, lit shelves and hanging bulbs at two
                    // apparent depths through the shopfront. Coordinates stay
                    // anchored to the bay as the eye travels past its doors.
                    float2 glassUv=texUv;
                    float2 rear=glassUv+float2(-dot(v,tangent),v.y)*1.64/max(.35,abs(dot(n,v)));
                    float2 shadow=abs(frac(rear*float2(.38,.62))-.5);
                    float pillar=smoothstep(.392,.477,shadow.x);
                    float drop=abs(frac(rear.x*.498)-.5);
                    float2 lightDist=float2(drop*2.01,(rear.y-.486)*1.64);
                    float bulb=exp2(-dot(lightDist,lightDist)*6.43);
                    float fac=1-smoothstep(62,148,length(cameraPos-input.world));
                    float2 jar=frac(rear*float2(6.33,2.28));
                    float row=(1-smoothstep(.087,.115,jar.y))*smoothstep(.88,1.2,rear.y);
                    float jarHeight=.49+.32*Hash23(floor(rear*float2(6.33,2.28))).y;
                    float jars=smoothstep(jarHeight-.04,jarHeight+.07,jar.y)
                                *smoothstep(.26,.34,min(jar.x,1-jar.x));
                    float back=clamp(.48+.17*shadow.y-.24*pillar+.25*row-.28*jars+2.26*bulb,.12,2.85);
                    float leaf=1.-smoothstep(.008,.03,abs(frac(texUv.x*.77)-.5));
                    float rail=1.-smoothstep(.019,.039,abs(texUv.y-2.97));
                    float shade=(1-.71*leaf)*(1-.85*rail);
                    emissive*=lerp(1,shade*back,fac);
                    emissive+=fac*shade*bulb*float3(.32,.165,.047);
                    emissive+=fac*float3(.021,.047,.107)*pow(1-saturate(dot(n,v)),2);
                    albedo*=.62;
                    roughness=.115;
                } else emissive *= lerp(0.18, 1.0, kFrame);
            }
        }
    } else if (tag==72) {
        return float4(albedo * clamp(emitStrength,1.4,7) * lerp(.60,.83,hudParams.w),1);
    } else if (tag==82) {
        const float rim=pow(1-saturate(abs(dot(n,v))),2);
        float scan=.5+.5*cos(18*(input.world.y-pacePosition.y)-5*time);
        return float4(float3(.99,.45,.08)*(.22+.22*scan+1.55*rim+.22*emitStrength),1);
    } else if (tag==80) {
        float ahead = texUv.x-raceInfo.x;
        float approach = 1-smoothstep(25,96,length(witchPos-nextGate.xyz));
        // Hand over colour, brightness and atmospheric attenuation at the
        // same pace so a previously dim ring cannot pop at the plane crossing.
        float handover=1-smoothstep(.68,1,abs(raceInfo.w));
        float live=ahead<.5 ? (raceInfo.x<.5 ? 1 : .46+.54*handover) : (ahead<1.5 ? .46*approach : 0);
        float3 tint=lerp(float3(.17,.66,1.2),float3(.025,1,.66),live);
        if(texUv.x==circuitInfo.x-1) tint = float3(1,.38,.055);
        float running=pow(saturate(cos(texUv.y*25.1327-time*4.5)),4);
        // Keep the next gate blue in harbour fog, without washing the
        // dark supporting frame or competing with the active green ring.
        float strength=lerp(ahead>1.5 ? .282 : 1.05,3.9+3*running,live);
        float3 lit=emitStrength>0 ? tint*emitStrength*strength : albedo+tint*.035;
        float direct=emitStrength>0 ? lerp(ahead>1.5?.082:.212,1,live) : live;
        return float4(direct>.999 ? lit : lerp(ApplyAerialPerspective(lit,input.world),lit,direct),1);
    } else if (tag==83) {
        float beam=.5+.5*cos(texUv.x*.072-time*5.3);
        return float4(lerp(float3(.11,.55,.92),albedo,.14)*(1.65+2.38*beam)*texUv.y,1);
    } else if (tag==86 || tag==87) {
        return float4(ApplyAerialPerspective(FestivalSurface(input,n,v,nightGlow),input.world),1);
    } else if (tag==85) {
        return float4(ApplyAerialPerspective(SkyFerryColor(input,n,v,nightGlow),input.world),1);
    } else if (tag==84) {
        return float4(ApplyAerialPerspective(EveningWalkColor(albedo,emitStrength,n,v,input.world,nightGlow),input.world),1);
    } else if (tag==81) {
        return float4(ApplyAerialPerspective(TaxiColor(albedo,emitStrength,n,v,input.extra.xy,input.color.a,input.world),input.world),1);
    }

    // Distance filter so high-frequency micro-patterns never shimmer at far range
    const float pixelSpan = max(length(dpdx), length(dpdy));
    roughness = max(roughness, saturate(pixelSpan * 0.02));

    // Screen-space DXR visibility & RTAO
    const float2 rt = trace ? SampleScreenRtLight(input.clip.xy, input.world, n)
                            : float2(SampleContactShadow(input.clip.xy), 1.0);
    const float directShadow = lerp(0.22, 1.0, rt.x);
    const float ao = rt.y;

    // Direct sun & moon GGX lighting
    float3 directLit = 0.0;
    if (sunDir.y > -0.02) {
        directLit += EvalBrdfDirect(n, v, sunDir, sunColor * sunIntensity, albedo, roughness, metallic) * directShadow;
    }
    if (moonDir.y > -0.02) {
        directLit += EvalBrdfDirect(n, v, moonDir, float3(0.34, 0.50, 0.92) * moonIntensity, albedo, roughness, metallic) * directShadow;
    }

    // DDGI RGB diffuse bounce + Fresnel specular sky / DXR glossy reflection
    float3 indirectDiff = lerp(ambientGroundColor, ambientSkyColor, n.y * 0.5 + 0.5) * 0.42;
    if (rtPhase3Params.x > 0.5) {
        const float4 gi = SampleClipmapDdgi(input.world, n, v);
        indirectDiff = lerp(indirectDiff, gi.rgb * rtPhase3Params.w, gi.a * 0.88);
    }
    const float ndv = saturate(dot(n, v));
    const float3 F0 = lerp(float3(0.04, 0.04, 0.04) + specularBoost * 0.04, albedo, metallic);
    const float3 F = FresnelSchlick(ndv, F0);
    const float3 kD = (1.0 - F) * (1.0 - metallic);
    const float3 reflDir = reflect(-v, n);
    const float reflGloss = (1.0 - roughness) * (1.0 - roughness);
    float3 skyEnv = ReflectedSkyWithClouds(input.world, reflDir);

    if (trace && dxrEnabled > 0.5 && roughness < 0.62) {
        Texture2D<float4> reflTex = ResourceDescriptorHeap[295];
        const int2 lastHalf = int2((uint2(screenSize) + 1u) / 2u) - 1;
        const float2 hPos = input.clip.xy * 0.5 - 0.5;
        const int2 hBase = int2(floor(hPos));
        const float2 hFrac = frac(hPos);
        float3 rSum = 0.0;
        float wSum = 0.0;
        float maskSum = 0.0;
        [unroll] for (int ry = 0; ry < 2; ++ry) {
            [unroll] for (int rx = 0; rx < 2; ++rx) {
                const float4 tap = reflTex.Load(int3(clamp(hBase + int2(rx, ry), 0, lastHalf), 0));
                if (tap.a > 0.0) {
                    const float bw = (rx ? hFrac.x : 1.0 - hFrac.x) * (ry ? hFrac.y : 1.0 - hFrac.y);
                    rSum += tap.rgb * bw;
                    maskSum += tap.a * bw;
                    wSum += bw;
                }
            }
        }
        if (wSum > 1e-4) {
            const float dxrMix = saturate(maskSum / wSum);
            skyEnv = lerp(skyEnv, rSum / wSum, dxrMix);
        }
    }
    const float3 envSpec = skyEnv * F * lerp(0.22, 1.25, reflGloss);

    // Local clustered neon/spot/rect/tube lights + Compute ReSTIR DI soft shadows
    float3 clusterDiff = 0.0, clusterSpec = 0.0;
    EvaluateClusteredLightsSplit(input.world, n, v, roughness, clusterDiff, clusterSpec);
    float3 localDiff = clusterDiff;
    float localVis = 1.0;
    if (trace && dxrEnabled > 0.5 && rtPhase3Params.z >= 1.0) {
        Texture2D<float4> restirTex = ResourceDescriptorHeap[305];
        const int2 lastHalf = int2((uint2(screenSize) + 1u) / 2u) - 1;
        const float2 hPos = input.clip.xy * 0.5 - 0.5;
        const int2 hBase = int2(floor(hPos));
        const float2 hFrac = frac(hPos);
        float4 rSum = 0.0;
        float wSum = 0.0;
        [unroll] for (int ry = 0; ry < 2; ++ry) {
            [unroll] for (int rx = 0; rx < 2; ++rx) {
                const float4 tap = restirTex.Load(int3(clamp(hBase + int2(rx, ry), 0, lastHalf), 0));
                const float bw = (rx ? hFrac.x : 1.0 - hFrac.x) * (ry ? hFrac.y : 1.0 - hFrac.y);
                rSum += tap * bw;
                wSum += bw;
            }
        }
        if (wSum > 1e-4) {
            const float4 restir = rSum / wSum;
            localVis = saturate(restir.a);
            localDiff = lerp(clusterDiff * lerp(0.24, 1.0, localVis), restir.rgb, 0.62);
        }
    }
    const float3 witchLit = WitchLanternLight(input.world, n);

    float3 color = directLit
                 + (kD * albedo * indirectDiff + envSpec) * ao
                 + albedo * kD * (localDiff + witchLit) * 0.92
                 + clusterSpec * lerp(0.25, 1.0, localVis) * (F + specularBoost * 0.12) * lerp(0.30, 1.25, reflGloss)
                 + emissive;

    if(tag==70 || tag==71) {
        // Broad luminous facades provide a stable kick on top of traced detail.
        // Two sharper bands run along the shoulder and the panoramic glass.
        float3 blue = float3(.12,.68,1.15);
        float3 hot = float3(1.18,.085,.26);
        float3 env = lerp(blue,hot,smoothstep(-.38,.58,reflDir.x));
        float sweep = .045*sin(witchPos.z*.053+time*.67);
        float strip = exp(-abs(reflDir.y-.14-sweep)*24) + .62*exp(-abs(reflDir.y-.60+sweep)*51);
        float contour = pow(1-ndv,3);
        // Metallic edging gets narrow reflections. Composite body paint
        // uses a broader clearcoat over a softly lit diffuse base.
        float sheen = 1-roughness;
        float3 rimEnv = lerp(float3(.22,.89,1.8),float3(1.7,.29,.08),step(0,reflDir.x));
        float hotSpot = pow(saturate(dot(reflDir,normalize(float3(.84,.23,-.55)))),118);
        float3 fill = lerp(float3(.046,.045,.092),float3(.39,.53,.60),saturate(n.y*.72+.4));
        fill += blue*saturate(-n.x)*.35 + hot*saturate(n.x)*.38;
        float3 local=input.world-witchPos;
        float3 hull=float3(dot(local,witchHeadRight.xyz),dot(local,witchHeadUp.xyz),dot(local,witchHeadForward.xyz));
        float gleam=.5+.5*cos(input.world.z*.104+input.world.x*.062);
        float3 signLight=lerp(float3(.085,.56,.80),float3(1.02,.09,.16),smoothstep(.1,.92,gleam));
        float fade=smoothstep(-1.2,.8,n.y);
        color = min(color,4.0);
        // Aluminized pearl paint and vermilion lacquer respond quite
        // differently to the white work lights over the flight deck.
        float lacquer = saturate((albedo.r-albedo.b)*2);
        float pearl = smoothstep(.52,.79,min(albedo.r,albedo.g));
        color *= lerp(float3(1,1,1),float3(1,.48,.39),lacquer);
        float grain=FastFbm2D(hull.xz*float2(13,67)+hull.y);
        float clearcoat=Pearlescent(hull,n,v,grain);
        float cavity=saturate(.5*(.72-hull.y))*saturate(1.2-abs(hull.x));
        color*=1-.23*cavity;
        float night=starVisibility;
        float inPort=night*(1-smoothstep(135,344,witchPos.y));
        float flank=smoothstep(-.64,.64,hull.x*.36+n.x*.76);
        float3 paintTint=lerp(float3(.82,.75,.92),float3(.40,.79,1.06),flank);
        float panels=smoothstep(.07,.34,abs(n.x))*.44+.56;
        // Chromatic key from signs, split at the crown of the monocoque.
        // The upper paint is broader and cooler in the open night sky.
        float3 skyTint=lerp(float3(.63,.71,.97),paintTint,inPort);
        float3 tint=lerp(float3(1,1,1),skyTint,night*pearl*panels);
        color*=tint*(1-night*(.45*pearl+.27*lacquer));
        color += albedo*tint*(.17*pearl + .65*lacquer)*(.21+.79*fade);
        color += float3(.69,.84,1.0)*clearcoat*(.24*pearl+.22*lacquer);
        color += float3(1.15,.74,.58)*pow(saturate(dot(reflDir,normalize(float3(.26,.64,.725)))),72)*sheen;
        color += signLight * (.05+.40*pow(saturate(1-ndv),2)) * fade;
        float2 ribbon=abs(float2(abs(hull.x)-1.52,hull.y));
        float turbine=exp(-dot(ribbon,ribbon)*1.36-abs(hull.z+3.2)*2.8);
        color+=float3(.02,.36,.57)*turbine*(.6+hudParams.w);
        float3 mirror=reflect(-v,n);
        float edgeHighlight=pow(saturate(1-abs(mirror.y-.15-.23*gleam)),48);
        color+=signLight*edgeHighlight*(.2+metallic*.7);
        color += albedo*tint*fill*(.50+.50*ao)*(1-.49*night*pearl)*(1-.71*metallic) + env*(.009 + contour*.34 + strip*(.09+.42*metallic));
        color += rimEnv * (hotSpot*.55 + .45*pow(strip,3)*metallic) * sheen;
        color += float3(.28,.36,.4)*pow(saturate(reflDir.y),14)*sheen*.35;
        color += float3(.65,.83,1.0)*pow(saturate(dot(reflDir,normalize(float3(-.45,.75,.3)))),26)*.52;
        if(tag==71) {
            // Dark laminated canopy. Distinct internal ribbon reflections
            // under the glass continue across the carbon-fibre braces.
            float3 external=DockCoat(input.world,reflDir,roughness,ndv,1);
            float3 localRefract=refract(-v,n,.695);
            float3 t=float3(dot(localRefract,witchHeadRight.xyz),dot(localRefract,witchHeadUp.xyz),dot(localRefract,witchHeadForward.xyz));
            float3 deck=hull+t*clamp((.335-hull.y)/min(-.01,t.y),0,2);
            float frameEdge=abs(deck.x)+.054*deck.z*deck.z;
            float console=exp(-abs(.568-frameEdge)*85);
            float ridge=exp(-abs(deck.z-.79)*38)*(1-smoothstep(.23,.46,abs(deck.x)));
            float3 cockpit=float3(.002,.009,.023)+float3(.015,.42,.52)*console+float3(.13,.37,.52)*ridge;
            float incident=.04+.78*pow(1-ndv,4);
            float arc=exp(-abs(reflDir.y-.22-.044*gleam)*55);
            float gleamTop=pow(saturate(dot(reflDir,normalize(float3(-.61,.50,.61)))),83);
            float3 optical=lerp(float3(.024,.074,.24),float3(.13,.42,.62),contour);
            color=cockpit+color*.065+skyEnv*incident*.57+optical*.20;
            color+=env*(.8*arc+.36*strip+.17*contour)+.65*external;
            color+=float3(.53,.89,1.3)*gleamTop;
            float2 pane=hull.xz*float2(37,27);
            float3 beads=Hash23(floor(pane));
            float drops=1-smoothstep(.055,.18,length(frac(pane)-.2-.6*beads.xy));
            float glints=drops*step(.65,beads.z)*weatherParamsA.x;
            color+=glints*signLight*.43;
            color+=ParadeLight(input.world,n,reflDir)*.82;
            color*=lerp(float3(1,1,1),float3(.30,.41,.56),approachForward.w);
            return float4(color,1);
        }
        // Flatter ceramic panels carry a shaded channel at the root. Satin
        // alloy gets sharper linear highlights, with darker occluded joints.
        float ax=abs(hull.x);
        float rootAO=exp(-abs(ax-.904)*10)*smoothstep(-2.9,-1.9,hull.z)*(1-smoothstep(1,2,hull.z));
        float lip=exp(-abs(ax-1.52)*2.6-abs(hull.z+2.62)*8.7);
        float porcelain=saturate(pearl*(1-.54*contour));
        float cloudPulse=.5+.5*sin(input.world.z*.062+input.world.x*.105);
        float3 key=lerp(float3(.38,.56,.80),float3(1,.87,.72),cloudPulse);
        float3 enamelWhite=key*(.15+.43*saturate(n.y))*albedo;
        float shade=smoothstep(.42,.56,metallic)*(1-lacquer);
        color=lerp(color,enamelWhite,.46*porcelain*night);
        color*=1-.53*rootAO-.18*lip;
        color*=1-.37*shade;
        float3 secondary=DockCoat(input.world,reflDir,roughness,ndv,0);
        color+=secondary*(.4+starVisibility*1.10)*(1+grain*.08);
        float facades=.5+.5*cos(.091*input.world.z+.035*input.world.x);
        float3 runningLight=lerp(float3(.90,.04,.19),float3(.014,.77,1.27),flank);
        color+=runningLight*inPort*(pearl+.19*metallic)*(.012+.075*facades)*(.5+.5*fade);
        // Reflected city lights tint the broad shoulder even at a shallow angle.
        color+=lerp(hot,blue,smoothstep(-2,2,hull.x))*(.018+.17*abs(n.x))*
            (pearl+.42*lacquer)*starVisibility*(1-smoothstep(140,330,witchPos.y));
        float cover=approachForward.w;
        color*=lerp(float3(1,1,1),float3(.32,.42,.58),cover);
        color+=cover*float3(.027,.078,.16)*pow(saturate(1-ndv),1.45);
        // More distinct lacquer and pearl under a cool overcast sky.
        float rim=smoothstep(.51,.97,1-ndv);
        color+=porcelain*(1-.81*cover)*float3(.043,.076,.121)*(.35+.65*saturate(n.y));
        color+=lacquer*rim*float3(.184,.053,.068);
        color+=ParadeLight(input.world,n,reflDir)*(.56+.44*metallic);
        return float4(color,1);
    }
    if(tag==3) {
        float edge=pow(saturate(1-ndv),3.5);
        // Street lamps grazing the low-emissivity outer glass pane.
        float stripe=pow(saturate(1-abs(reflDir.y-.13)*5),2);
        float3 reflection=lerp(float3(.026,.125,.18),float3(.16,.042,.085),smoothstep(-1,1,reflDir.x));
        color += reflection*(.10+stripe*.45)*edge*(.42+.58*weatherParamsA.x);
    }
    if ((tag==2 || tag==0 || tag==30) && n.y>.48 && input.world.y<43) {
        color=WetStreetSurface(input.world,v,n,roughness,nightGlow,tag,color,albedo,pixelSpan);
        if(tag==2 || tag==30) color+=TrafficLights(input.world,time,color);
        // Soft hull contact and reflected engine light locate a hovering
        // racer above the pavement, especially in close pursuit view.
        float3 d=input.world-witchPos;
        if(d.y<0 && d.y>-22 && dot(d.xz,d.xz)<175) {
            float2 car=float2(dot(d.xz,witchHeadRight.xz),dot(d.xz,witchHeadForward.xz));
            float clearance=1-smoothstep(2,22,-d.y);
            float2 shadow=(car+float2(.12,.15)*d.y)/float2(3.22,4.20);
            float2 wing=(car+float2(0,1.52))/float2(5.4,1.6);
            float aoHull=max(exp2(-dot(shadow,shadow)),exp2(-dot(wing,wing)));
            color*=1-.73*aoHull*clearance;
            float2 lightSpot=(float2(abs(car.x),car.y)-float2(1.54,-3.67))/float2(.98,2.51);
            color+=float3(.03,.32,.63)*clearance*exp2(-dot(lightSpot,lightSpot))*(.42+hudParams.w);
        }
    } else if (tag<=5 && input.world.y<26) {
        // Warm spill over the lower arcade and restaurant interiors.
        color+=LanternLight(input.world,n,albedo,nightGlow);
    }
    color=StallBounce(color,input.world,n,v,albedo,roughness,tag,nightGlow);
    if(tag==7 || tag==8 || tag==28) {
        // The upper tier of canal advertising keeps its dark-blue ground
        // when the viewer joins the parade. Street signs retain full output.
        float stage=(1-smoothstep(38,72,abs(cameraPos.x)))
            *(1-smoothstep(18,53,abs(cameraPos.y-124)))
            *(1-smoothstep(368,420,abs(cameraPos.z+555)))
            *(1-smoothstep(86,118,abs(input.world.x)))*smoothstep(59,91,input.world.y);
        float orange=smoothstep(.18,.68,color.r-color.b);
        float3 twilight=lerp(float3(.30,.40,.50),float3(.062,.123,.195),orange);
        color=lerp(color,color*twilight,stage);
    }
    float3 atm=ApplyAerialPerspective(color,input.world);
    // Blend out the underlying sea-level extinction for the upper parts of
    // towers. HarborMist integrates the altitude-dependent haze below.
    float dry=smoothstep(100,352,cameraPos.y)*smoothstep(0,255,input.world.y);
    float range=length(cameraPos-input.world);
    float above=dry*starVisibility*smoothstep(355,1530,range);
    float distanceHaze=smoothstep(780,2450,range)*starVisibility*smoothstep(94,259,cameraPos.y);
    float3 blended=lerp(atm,color,.39*above);
    // Let the fine window field recede faster than the larger beacons.
    if(tag==3) blended*=1-.38*distanceHaze;
    color=HarborMist(blended,input.world);
    return float4(color, 1.0);
}

[earlydepthstencil]
float4 PSMain(CityVSOut input, bool front : SV_IsFrontFace) : SV_Target0 {
    return ShadeCity(input, front, true);
}

[earlydepthstencil]
float4 RasterPS(CityVSOut input, bool front : SV_IsFrontFace) : SV_Target0 {
    return ShadeCity(input, front, false);
}
