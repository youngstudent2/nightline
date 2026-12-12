#ifndef WW_CLOUD_MARCH
#define WW_CLOUD_MARCH
#include "Common/RayScreen.hlsli"
#include "Common/CloudVolume.hlsli"
float4 UpperCloudsLayer(float3 ray, float limit) {
    const float dist = (3800.0 - cameraPos.y) / (abs(ray.y) < 1e-6 ? 1e-6 : ray.y);
    if (dist <= 0.0 || dist > limit) return float4(0, 0, 0, 1);
    const float2 xz = cameraPos.xz + ray.xz * dist + windParams.w * float2(1.55, -0.48);
    const float2 swept = float2(xz.x * 0.00013 + xz.y * 0.00025, xz.y * 0.00090 - xz.x * 0.00015);
    const float strand = Fbm3(float3(swept + float2(4.1, -8.2), 3.1));
    const float mask = smoothstep(0.38, 0.76, Noise3(float3(swept * 0.46, 7.1)));
    const float cloud = smoothstep(0.55, 0.79, strand) * mask;
    if (cloud <= 0.001) return float4(0, 0, 0, 1);
    const float rim = MiePhase(dot(ray, sunDir), 0.66);
    const float twilight = TwilightBand();
    const float3 sunTint = lerp(sunColor, float3(1.0, 0.58, 0.30), twilight * 0.78);
    const float3 tint = ambientSkyColor * 0.55 + sunTint * sunIntensity * (0.40 + rim * 0.55) +
                        float3(0.20, 0.28, 0.48) * moonIntensity * 0.24;
    const float nightFade = 1.0 - starVisibility * 0.72;
    const float alpha = cloud * 0.26 * nightFade * (1.0 - smoothstep(11000.0, 36000.0, dist));
    return float4(tint * alpha, 1.0 - alpha);
}

float4 LowCloudsLayer(float3 ray, float3 air, float2 pixel, float2 interval, out float layerDistance) {
    layerDistance = 0;
    float entry = interval.x, exit = interval.y;
    const bool inLayer = cameraPos.y >= CloudBase && cameraPos.y <= CloudTop;
    if (exit <= entry) return float4(0, 0, 0, 1);

    const int maxSteps = 72;
    const float offset = InterleavedNoise(pixel + 5.588238 * fmod(taaParams.w, 64.0));
    exit = min(exit,22000.0);
    if (exit <= entry) return float4(0,0,0,1);
    float edge = entry;
    float3 lightSum = 0.0;
    float transmit = 1.0;

    const float sunCos = dot(ray, sunDir);
    const float sunPhase = lerp(MiePhase(sunCos, 0.72), MiePhase(sunCos, -0.25), 0.28);
    const float moonPhase = MiePhase(dot(ray, moonDir), 0.58);
    const float twilight = TwilightBand();

    const float3 warmSun = lerp(sunColor, float3(1.0, 0.54, 0.22), twilight * 0.72);
    const float3 sunlight = warmSun * sunIntensity * (0.48 + sunPhase * 0.92);
    const float3 moonlight = float3(0.22, 0.34, 0.68) * moonIntensity * (0.32 + moonPhase * 0.52);
    // Signature Studio Ghibli painted periwinkle-cobalt cloud undersides vs bright creamy sunlit billows!
    const float3 dayShadow = lerp(float3(0.18, 0.30, 0.56), float3(0.30, 0.43, 0.70), saturate(sunIntensity * 0.45));
    const float3 twilightShadow = float3(0.20, 0.13, 0.36);
    const float3 nightShadow = float3(0.012, 0.022, 0.056);
    const float3 baseAmbient = lerp(lerp(dayShadow, twilightShadow, twilight), nightShadow, starVisibility);

    // Geometric spacing retains short steps next to the camera on horizontal paths.
    float ratio = pow((exit+420)/(entry+420),1.0/maxSteps);
    [loop] for (int i=0; i<maxSteps; ++i) {
        float next = (edge+420)*ratio-420;
        float fineStep = next-edge;
        float dist = edge + offset*fineStep;
        edge = next;
        float3 samplePos = cameraPos+dist*ray;
        float density = CloudDensity3D(samplePos);
        if (density<=0.001) continue;
        float lit = 0.0;
        float silver = 0.0;
        if (sunIntensity > 0.02) {
            const float relief = CloudDensity3D(samplePos + sunDir * 64.0);
            const float sunShadow = relief * 1.35 +
                CloudDensity3D(samplePos + sunDir * 145.0) * 0.83 +
                CloudDensity3D(samplePos + sunDir * 355.0) * 0.64;
            const float beer = max(exp(-sunShadow * 1.68), exp(-sunShadow * 0.40) * 0.40);
            const float powder = 1.0 - 0.56 * exp(-density * 3.4);
            // A density difference along the incident ray models light on the facing side of each lobe.
            const float facing = saturate(0.40 + 2.8*(density-relief));
            lit = beer*lerp(0.64,1.0,powder) + facing*0.35*(1-beer);
        }
        if (moonIntensity > 0.10) {
            silver = exp(-CloudEnvelope3D(samplePos + moonDir * 145.0) * 1.65);
        }

        const float hNorm = saturate((samplePos.y - CloudBase) / (CloudTop - CloudBase));
        const float underside = 1.0 - hNorm;
        const float3 warmUnderbelly = sunlight * twilight * pow(underside, 1.15) * 0.62 *
                                      lerp(float3(0.92, 0.28, 0.42), float3(1.0, 0.80, 0.52), lit);
        // Neo-Kyoto cyberpunk city light pollution glow scattered up onto low rain clouds
        const float cityDistSq = dot(samplePos.xz - float2(0.0, 20.0), samplePos.xz - float2(0.0, 20.0));
        const float nightMask = saturate(lighthouseBeamDirAndNightGlow.w * 1.1 + starVisibility * 0.9);
        const float cityPulse = exp(-cityDistSq / (780.0 * 780.0)) * pow(underside, 1.35) * nightMask;
        const float3 cityHue = lerp(float3(0.14, 0.58, 0.86), float3(0.92, 0.26, 0.58),
                                    smoothstep(-160.0, 160.0, samplePos.x - samplePos.z * 0.25));
        const float3 cityUnderGlow = cityHue * cityPulse * (0.28 + 0.14 * saturate(weatherParamsA.x));

        const float3 crownTint = lerp(float3(1.00, 0.99, 0.94), float3(1.00, 0.88, 0.72), twilight);
        float3 light =
            baseAmbient * (0.56 + 0.54 * hNorm) +
            sunlight * crownTint * (0.06 + lit * 1.38 + lit * lit * 0.64) +
            moonlight * (0.04 + silver * 0.68) +
            warmUnderbelly +
            cityUnderGlow;

        light *= lerp(float3(1,1,1),float3(.29,.36,.48),weatherParamsA.w*(.7+.3*underside));
        if (weatherParamsB.x > 0.01) {
            float3 delta = samplePos-weatherLightningPos.xyz;
            light += float3(0.78,0.83,1)*weatherParamsB.x*8/(1+dot(delta,delta)*0.000018);
        }
        const float aerial = exp(-dist * fogDensity * 0.30);
        const float3 inscatter = lerp(air, light, aerial);
        const float nearFade = inLayer ? lerp(0.82,1,smoothstep(0,35,dist)) : 1.0;
        const float distanceFade = (1.0 - smoothstep(10500.0, 22000.0, dist)) * nearFade;
        // Crisp Ghibli painted volumetric density: solid sunlit cauliflower silhouettes + zero banding!
        const float sigma = lerp(0.0105, 0.0042, starVisibility);
        const float opacity = 1.0 - exp(-density * fineStep * sigma * distanceFade);
        layerDistance += transmit * opacity * dist;
        lightSum += transmit * opacity * inscatter;
        transmit *= 1.0 - opacity;
        if (transmit < 0.020) break;
    }
    layerDistance /= max(1e-5,1-transmit);
    return float4(lightSum, transmit);
}


float4 TraceCloudLayer(float3 ray, float2 pixel, float limit, out float layerDistance) {
    layerDistance = 0;
    float2 span = CloudInterval(ray,limit);
    if (atmosPhase4Params.w < 0.5 || span.x >= limit || span.y <= span.x) return float4(0,0,0,1);
    float4 upper = UpperCloudsLayer(ray,limit);
    float4 low = LowCloudsLayer(ray,Atmosphere(ray),pixel,span,layerDistance);
    if (upper.a < 1 && low.a > 0.99) layerDistance = (3800-cameraPos.y)/max(ray.y,1e-5);
    // Long, nearly horizontal paths must dissolve into the same sky as the
    // neighboring ray which just misses the cloud layer.
    float4 integrated = float4(low.rgb + low.a*upper.rgb, low.a*upper.a);
    float horizonBlend = smoothstep(.015,.335,abs(ray.y));
    float fade = lerp(1,horizonBlend,starVisibility*(1-smoothstep(435,555,cameraPos.y)));
    return lerp(float4(0,0,0,1),integrated,fade);
}
#endif
