#include "Common/SharedCB.hlsli"
#include "Common/Noise.hlsli"

cbuffer PostPass : register(b1) { uint resolvedSceneSlot; uint uiVisible; uint skipFlightHud; }
Texture2D<float> sceneDepth : register(t1);
SamplerState linearClamp : register(s0);

float4 FullscreenVS(uint vertex : SV_VertexID) : SV_Position {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float4 SkyVS(uint vertex : SV_VertexID) : SV_Position {
    const float2 uv = float2((vertex << 1) & 2, vertex & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float3 AgxDefaultContrastApprox(float3 x) {
    return ((((((15.5*x - 40.14)*x + 31.96)*x - 6.868)*x + 0.4298)*x + 0.1191)*x - 0.00232);
}

float3 AgxPunchy(float3 hdr) {
    // Official AgX with calibrated Studio Ghibli Punchy look (applied in AgX display space
    // prior to the gamma-2.2 EOTF, then returned to linear display light for 3D LUT + SDR/HDR10).
    float3 v = max(0.0, hdr) * 1.65;
    float3 inset = float3(dot(v, float3(0.842479062, 0.078433600, 0.079223745)),
                          dot(v, float3(0.042328242, 0.878468636, 0.079166127)),
                          dot(v, float3(0.042375655, 0.078433600, 0.879142974)));
    float3 logValue = clamp(log2(max(inset, 1e-10)), -12.47393, 4.026069);
    v = AgxDefaultContrastApprox((logValue + 12.47393) / 16.499999);
    float3 outset = saturate(float3(dot(v, float3(1.196879005, -0.098020881, -0.099029744)),
                                    dot(v, float3(-0.052896852, 1.151903130, -0.098961177)),
                                    dot(v, float3(-0.052971636, -0.098043450, 1.151073673))));
    const float luma = dot(outset, float3(0.2126, 0.7152, 0.0722));
    float3 punchy = pow(outset, 1.28);
    punchy = saturate(luma + 1.21 * (punchy - luma));
    return pow(punchy, 2.2);
}

float3 SampleGrade(float3 c) {
    Texture3D<float4> day = ResourceDescriptorHeap[106];
    Texture3D<float4> twilight = ResourceDescriptorHeap[107];
    Texture3D<float4> night = ResourceDescriptorHeap[108];
    float3 uvw = (c * 31.0 + 0.5) / 32.0;
    float3 graded = 0;
    if (postOpticalD.x > 0) graded += day.SampleLevel(linearClamp, uvw, 0).rgb * postOpticalD.x;
    if (postOpticalD.y > 0) graded += twilight.SampleLevel(linearClamp, uvw, 0).rgb * postOpticalD.y;
    if (postOpticalD.z > 0) graded += night.SampleLevel(linearClamp, uvw, 0).rgb * postOpticalD.z;
    return lerp(c, graded, postOpticalD.w);
}

float3 GradeLinearDisplay(float3 c) {
    const float l = dot(c, float3(0.2126, 0.7152, 0.0722));
    const float chroma = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
    const float satAmt = gradeParams.z + gradeParams.w * 0.08 * (1.0 - saturate(chroma * 2.0));
    c = lerp(float3(l, l, l), c, satAmt);
    c = lerp(c, float3(l, l, l), smoothstep(0.78, 1.0, l) * gradeLift.w * 0.25);
    c *= lerp(gradeLift.rgb, float3(1.0, 1.0, 1.0), smoothstep(0.0, 0.5, l));
    c *= lerp(float3(1.0, 1.0, 1.0), lerp(float3(0.86, 0.95, 1.14), float3(1.04, 1.01, 0.96), smoothstep(0.35, 0.85, l)), forestAtmos.x * 0.6);
    return saturate(c);
}

float3 LinearToSRGB(float3 value) {
    const float3 low = value * 12.92;
    const float3 high = 1.055 * pow(max(0.0, value), 1.0 / 2.4) - 0.055;
    return lerp(low, high, step(0.0031308, value));
}

float Luma(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }

// High-quality edge-aware FXAA over HDR scene buffer (razor-clean grass, sails, hat brim & branches!)
float3 SampleSceneFXAA(float2 uv) {
    Texture2D<float4> resolvedScene = ResourceDescriptorHeap[resolvedSceneSlot];
    const float2 px = displayMetrics.zw;
    const float3 rgbM  = max(0.0, resolvedScene.SampleLevel(linearClamp, uv, 0).rgb);
    const float3 rgbNW = max(0.0, resolvedScene.SampleLevel(linearClamp, uv + float2(-px.x, -px.y), 0).rgb);
    const float3 rgbNE = max(0.0, resolvedScene.SampleLevel(linearClamp, uv + float2( px.x, -px.y), 0).rgb);
    const float3 rgbSW = max(0.0, resolvedScene.SampleLevel(linearClamp, uv + float2(-px.x,  px.y), 0).rgb);
    const float3 rgbSE = max(0.0, resolvedScene.SampleLevel(linearClamp, uv + float2( px.x,  px.y), 0).rgb);

    // Compute edge contrast in perceptual Reinhard-compressed luma so bright speculars don't over-blur
    const float lM  = Luma(rgbM  / (1.0 + rgbM));
    const float lNW = Luma(rgbNW / (1.0 + rgbNW));
    const float lNE = Luma(rgbNE / (1.0 + rgbNE));
    const float lSW = Luma(rgbSW / (1.0 + rgbSW));
    const float lSE = Luma(rgbSE / (1.0 + rgbSE));

    const float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    const float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    const float range = lMax - lMin;
    if (range < max(0.0312, lMax * 0.0833)) return rgbM;

    float2 dir = float2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
    const float dirReduce = max((lNW + lNE + lSW + lSE) * 0.03125, 1.0 / 128.0);
    const float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, -6.0, 6.0) * px;

    const float3 rgbA = 0.5 * (
        max(0.0, resolvedScene.SampleLevel(linearClamp, uv + dir * (1.0 / 3.0 - 0.5), 0).rgb) +
        max(0.0, resolvedScene.SampleLevel(linearClamp, uv + dir * (2.0 / 3.0 - 0.5), 0).rgb));
    const float3 rgbB = rgbA * 0.5 + 0.25 * (
        max(0.0, resolvedScene.SampleLevel(linearClamp, uv + dir * -0.5, 0).rgb) +
        max(0.0, resolvedScene.SampleLevel(linearClamp, uv + dir *  0.5, 0).rgb));
    const float lB = Luma(rgbB / (1.0 + rgbB));
    return (lB < lMin || lB > lMax) ? rgbA : rgbB;
}

float3 SampleSceneTaaSharpen(int2 pixel, float sharp) {
    Texture2D<float4> resolvedScene = ResourceDescriptorHeap[resolvedSceneSlot];
    const float3 c = max(0.0, resolvedScene.Load(int3(pixel, 0)).rgb);
    const int2 maxPx = int2(displayMetrics.xy) - 1;
    const float3 n = max(0.0, resolvedScene.Load(int3(clamp(pixel + int2( 0, -1), 0, maxPx), 0)).rgb);
    const float3 s = max(0.0, resolvedScene.Load(int3(clamp(pixel + int2( 0,  1), 0, maxPx), 0)).rgb);
    const float3 w = max(0.0, resolvedScene.Load(int3(clamp(pixel + int2(-1,  0), 0, maxPx), 0)).rgb);
    const float3 e = max(0.0, resolvedScene.Load(int3(clamp(pixel + int2( 1,  0), 0, maxPx), 0)).rgb);
    const float3 avg4 = 0.25 * (n + s + w + e);
    const float3 lo = min(c, min(min(n, s), min(w, e)));
    const float3 hi = max(c, max(max(n, s), max(w, e)));
    return clamp(c + (c - avg4) * sharp, lo, hi);
}

float Ink(float sd) { return 1.0 - smoothstep(-0.55, 0.65, sd); }

float3 HudAccent(float3 srgb) {
    if (postOpticalC.y < 0.5) return srgb;
    return pow((srgb + 0.055) / 1.055, 2.4); // All HUD accents are above the sRGB toe.
}

#include "Common/FlightDisplay.hlsli"
#include "Common/TurbineMist.hlsli"

float3 GodRayComposite(float2 fullUv, int2 rPx) {
    if (dxrEnabled <= 0.5) return 0;
    Texture2D<float4> fog = ResourceDescriptorHeap[20];
    const float2 ndc = fullUv * float2(2, -2) + float2(-1, 1);
    const float2 window = ndc * tan(fovY * 0.5) * float2(aspect, 1.0);
    const float z = sceneDepth.Load(int3(rPx, 0));
    const float distanceToEye = min(480.0, (proj[3][2] / max(1e-6, z - proj[2][2])) * sqrt(1.0 + dot(window, window)));
    const int2 quarterSize = int2((uint2(screenSize) + 3u) / 4u);
    const float2 samplePos = fullUv * screenSize * 0.25 - 0.5;
    const int2 origin = int2(floor(samplePos));
    const float2 weight = frac(samplePos);
    float3 sum = 0.0;
    float weightSum = 0.0;
    [unroll] for (int y = 0; y < 2; ++y) {
        [unroll] for (int x = 0; x < 2; ++x) {
            const float4 tap = fog.Load(int3(clamp(origin + int2(x, y), 0, quarterSize - 1), 0));
            const float depthWeight = exp(-abs(tap.a - distanceToEye) / max(1.5, distanceToEye * 0.07));
            const float w = (x == 0 ? 1.0 - weight.x : weight.x) *
                            (y == 0 ? 1.0 - weight.y : weight.y) * depthWeight;
            sum += tap.rgb * w;
            weightSum += w;
        }
    }
    return weightSum > 1e-4 ? (sum / weightSum) : 0.0;
}

float3 ApplySilhouetteInk(float3 scene, int2 px, float z, float dC) {
    if (z <= 0 || dC >= 175) return scene;
    Texture2D<float> witchMask = ResourceDescriptorHeap[124];
    Texture2D<float4> water = ResourceDescriptorHeap[62];
    if (witchMask.Load(int3(px, 0)) > 0.5 || water.Load(int3(px, 0)).a > 0.15) return scene;
    int2 hi = int2(screenSize) - 1;
    float4 z4 = float4(sceneDepth.Load(int3(max(px - int2(1,0), 0), 0)),
                       sceneDepth.Load(int3(min(px + int2(1,0), hi), 0)),
                       sceneDepth.Load(int3(max(px - int2(0,1), 0), 0)),
                       sceneDepth.Load(int3(min(px + int2(0,1), hi), 0)));
    float4 d = min(300.0, proj[3][2] / max(1e-6, z4 - proj[2][2]));
    float diff = max(abs(d.x-d.y), abs(d.z-d.w)) / max(dC, 2.0);
    float edge = smoothstep(0.16, 0.38, diff) * (1 - smoothstep(65, 175, dC));
    return lerp(scene, scene * float3(0.42, 0.45, 0.58), edge * postOpticalC.x);
}

float3 EncodePQ(float3 linear2020) {
    float3 p = pow(saturate(linear2020), 2610.0 / 16384.0);
    return pow((3424.0 / 4096.0 + (2413.0 / 128.0) * p) /
               (1.0 + (2392.0 / 128.0) * p), 2523.0 / 32.0);
}

float4 FinishScene(float4 position, bool compositeUi) {
    Texture2D<float4> bloom = ResourceDescriptorHeap[93];
    const float2 fullUv = position.xy * displayMetrics.zw;
    const int2 px = int2(position.xy), rPx = RenderPixel(fullUv);
    if (renderParams.z > 0.5) {
        Texture2D<float2> vectors = ResourceDescriptorHeap[60];
        Texture2D<float> reactive = ResourceDescriptorHeap[122];
        Texture2D<float> witch = ResourceDescriptorHeap[124];
        float2 v = vectors.Load(int3(rPx, 0));
        if (!all(isfinite(v)) || any(abs(v) > 1)) return float4(1, 1, 0, 1);
        float magnitude = sqrt(saturate(40 * length(v)));
        float2 direction = v / max(length(v), 1e-7);
        float3 rgb = 0.075 + magnitude * (0.5 + 0.5 * float3(direction, -direction.x));
        float coverage = reactive.Load(int3(rPx, 0));
        if (coverage > 0.2) rgb = lerp(rgb, float3(1, 0, 0.72), 0.28 * coverage);
        if (witch.Load(int3(rPx, 0)) > 0.5) {
            [unroll] for (int i = 0; i < 4; ++i) {
                const int2 delta[4] = {int2(-1,0),int2(1,0),int2(0,-1),int2(0,1)};
                if (witch.Load(int3(clamp(rPx + delta[i], 0, int2(screenSize)-1), 0)) < 0.5) rgb = float3(0,1,1);
            }
        }
        return float4(saturate(rgb), 1);
    }
    float3 scene = prevWitchPos.w > 0.5 ? SampleSceneTaaSharpen(px, gradeMisc.y) : SampleSceneFXAA(fullUv);
    float4 ui = 0;
    if (compositeUi) {
        Texture2D<float4> uiTex = ResourceDescriptorHeap[117];
        ui = uiTex.SampleLevel(linearClamp, fullUv, 0);
        // The edge vignette is at most 42% opaque. Frost only the translucent drawer,
        // using resolved linear scene color. Text and the unobstructed vista stay sharp.
        if (ui.a > 0.7 && ui.a < 0.999) {
            Texture2D<float4> resolved = ResourceDescriptorHeap[resolvedSceneSlot];
            float2 radius = displayMetrics.zw * clamp(displayMetrics.y / 1080.0, 0.72, 2.0) * 4.0;
            float3 soft = scene * 0.2;
            soft += resolved.SampleLevel(linearClamp, fullUv + radius * float2(-1.5, -0.5), 0).rgb * 0.2;
            soft += resolved.SampleLevel(linearClamp, fullUv + radius * float2(0.5, -1.5), 0).rgb * 0.2;
            soft += resolved.SampleLevel(linearClamp, fullUv + radius * float2(1.5, 0.5), 0).rgb * 0.2;
            soft += resolved.SampleLevel(linearClamp, fullUv + radius * float2(-0.5, 1.5), 0).rgb * 0.2;
            scene = lerp(scene, soft, smoothstep(0.7, 0.84, ui.a));
        }
    }
    float z = sceneDepth.Load(int3(rPx, 0));
    float depth = OpticalViewDepth(z);
    if (postOpticalB.y > 0.01) {
        Texture2D<float4> bokeh = ResourceDescriptorHeap[115];
        Texture2D<float> witchMask = ResourceDescriptorHeap[124];
        if (witchMask.Load(int3(rPx, 0)) <= 0.5) {
            float4 blurred = bokeh.SampleLevel(linearClamp, fullUv, 0);
            float coverage = saturate(abs(OpticalCoc(depth)) / 1.5);
            scene = lerp(scene, blurred.rgb, saturate(blurred.a * postOpticalB.y) * coverage);
        }
    }
    if (postOpticalC.x > 0.005) scene = ApplySilhouetteInk(scene, rPx, z, depth);
    scene += TurbineMist(fullUv,z);
    float3 hdr = scene + bloom.SampleLevel(linearClamp, fullUv, 0).rgb * postOpticalA.z +
                 GodRayComposite(fullUv, rPx) * max(0.75, gradeMisc.w * (1.0 + 0.8 * forestAtmos.x));
    if (postOpticalB.x > 0.001) {
        Texture2D<float4> flare = ResourceDescriptorHeap[109];
        hdr += flare.SampleLevel(linearClamp, fullUv, 0).rgb * postOpticalB.x;
    }
    Texture2D<float2> exposure = ResourceDescriptorHeap[104];

    const float autoExp = (postOpticalA.x > 0.5) ? exposure.Load(int3(0,0,0)).x : 1.0;
    const float baseExp = gradeParams.x * exp2(postOpticalA.y);
    // Keep signage bright and retain true blacks under the overpasses.
    hdr *= baseExp * autoExp * lerp(1.0,.71,starVisibility);
    float3 color = GradeLinearDisplay(SampleGrade(AgxPunchy(hdr)));
    const float2 vPos = fullUv * 2.0 - 1.0;
    const float r2 = dot(vPos, vPos);
    const float speedSense = smoothstep(60.0,103.0,witchSpeed);
    const float vig = 1.0 - r2 * (gradeMisc.x + 0.045 * speedSense);
    color *= vig;
    // Retain separation in dark paint and curtain walls after SDR conversion.
    float nightLift=1-smoothstep(.10,.5,dot(color,float3(.2126,.7152,.0722)));
    color+=float3(.0022,.0026,.0028)*nightLift*starVisibility;
    float brightness=dot(color,float3(.2126,.7152,.0722));
    color=lerp(color,brightness.xxx,.065*nightLift*starVisibility);
    if (speedSense > 0.01) {
        const float ang = atan2(vPos.y, vPos.x);
        const float streak = smoothstep(0.68, 0.98, sin(ang * 34.0 + floor(time * 24.0) * 1.7) * 0.5 + 0.5) *
                             smoothstep(0.60, 1.32, r2);
        color += float3(0.95, 0.98, 1.0) * streak * speedSense * 0.055;
    }
    const float dither = Hash23(floor(position.xy)).y - 0.5;
    color = saturate(color);
    if (postOpticalC.y > 0.5) {
        color = pow(color, gradeParams.y);
        float peakRatio = postOpticalC.z / max(postOpticalC.w, 80.0);
        float excess = max(0.0, max(hdr.r, max(hdr.g, hdr.b)) - 1.4);
        float boost = 1 + (peakRatio - 1) * (excess / (excess + 4));
        float3 lin709 = skipFlightHud ? color * boost : FlightHUD(color * boost, position.xy);
        if (compositeUi) {
            float3 s = saturate(ui.rgb / max(ui.a, 1e-4));
            float3 uiLin = lerp(s / 12.92, pow((s + 0.055) / 1.055, 2.4), step(0.04045, s));
            lin709 = lerp(lin709, uiLin, ui.a);
        }
        float3 lin2020 = float3(dot(lin709, float3(0.6274040, 0.3292820, 0.0433136)),
                                dot(lin709, float3(0.0690970, 0.9195400, 0.0113612)),
                                dot(lin709, float3(0.0163916, 0.0880132, 0.8955950)));
        return float4(saturate(EncodePQ(lin2020 * (postOpticalC.w / 10000.0)) + dither / 1023.0), 1);
    }
    const float srgbContrast = gradeParams.y;
    float3 srgb = saturate((LinearToSRGB(color) - 0.5) * srgbContrast + 0.5);
    if (!skipFlightHud) srgb = FlightHUD(srgb, position.xy);
    if (compositeUi) srgb = ui.rgb + srgb * (1 - ui.a);
    return float4(saturate(srgb + dither / 255.0), 1);
}

float4 FlightHudPS(float4 position : SV_Position) : SV_Target0 {
    Texture2D<float4> image = ResourceDescriptorHeap[136];
    float3 scene = image.Load(int3(int2(position.xy),0)).rgb;
    if (postOpticalC.y < 0.5) return float4(FlightHUD(scene, position.xy), 1);
    // Decode PQ into linear Rec.709 for the same paper-white HUD used by the single-pass path.
    float3 p = pow(scene, 32.0 / 2523.0);
    float3 rgb2020 = pow(max(p - 3424.0/4096.0, 0) / (2413.0/128.0 - 2392.0/128.0*p),
                         16384.0 / 2610.0) * (10000.0 / postOpticalC.w);
    float3 rgb709 = mul(float3x3(1.66049,-0.58764,-0.07285, -0.12455,1.1329,-0.00835,
                                 -0.01815,-0.10058,1.11873), rgb2020);
    rgb709 = FlightHUD(rgb709, position.xy);
    rgb2020 = mul(float3x3(0.627404,0.329282,0.043314, 0.069097,0.91954,0.011362,
                           0.016392,0.088013,0.895595), rgb709);
    return float4(EncodePQ(rgb2020 * (postOpticalC.w / 10000.0)), 1);
}

float4 PostPS(float4 position : SV_Position) : SV_Target0 {
    return FinishScene(position, uiVisible != 0u);
}

// Specialization removes even the uniform visibility branch from normal flight.
float4 PostClosedPS(float4 position : SV_Position) : SV_Target0 {
    return FinishScene(position, false);
}
