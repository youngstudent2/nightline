#ifndef WW_ATMOSPHERE
#define WW_ATMOSPHERE
#include "Common/Noise.hlsli"
#include "Common/FroxelFog.hlsli"

#ifndef WW_LINEAR_WRAP_DECLARED
#define WW_LINEAR_WRAP_DECLARED
SamplerState linearWrap : register(s2);
#endif

static const float Pi = 3.14159265359;

float RayleighPhase(float mu) { return 3.0 * (1.0 + mu * mu) / (16.0 * Pi); }

float MiePhase(float mu, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * Pi * pow(max(0.001, 1.0 + g2 - 2.0 * g * mu), 1.5));
}

float TwilightBand() {
    const float dawn = smoothstep(5.2, 5.85, timeOfDay) * (1.0 - smoothstep(6.40, 7.15, timeOfDay));
    const float dusk = smoothstep(16.85, 17.80, timeOfDay) * (1.0 - smoothstep(18.50, 19.35, timeOfDay));
    return max(dawn, dusk);
}

float3 AnalyticAtmosphere(float3 ray) {
    const float h = max(0.0, ray.y);
    const float airMass = rsqrt(h * h + 0.020);
    const float sunCos = dot(ray, sunDir);
    const float nearHorizon = exp(-h * (4.1 + 0.18 * airMass));
    const float sunSide = 0.65 + 0.35 * saturate(dot(normalize(float3(ray.x, 0.001, ray.z)),
                                                     normalize(float3(sunDir.x, 0.001, sunDir.z))));
    const float dawnDusk = TwilightBand();
    const float3 horizon = skyHorizonColor * lerp(1.0, sunSide, dawnDusk);
    float3 color = lerp(skyZenithColor, horizon, nearHorizon);

    // Rich Ghibli layered twilight gradient (apricot horizon -> coral rose -> deep cobalt zenith!)
    const float facing = pow(saturate(sunCos * 0.50 + 0.50), 2.6);
    const float isMorning = step(timeOfDay, 12.0);
    const float3 cobalt = lerp(float3(0.025, 0.048, 0.285), float3(0.036, 0.175, 0.540), isMorning);
    const float3 coral = lerp(float3(0.32, 0.125, 0.295), float3(0.92, 0.265, 0.195), facing);
    const float3 apricot = lerp(float3(0.62, 0.26, 0.21), float3(1.58, 0.64, 0.20), facing);
    const float3 twilightSky = lerp(lerp(coral, cobalt, smoothstep(0.068, 0.36, h)),
                                    apricot, exp(-h * lerp(14.5, 9.5, facing)));
    color = lerp(color, twilightSky, dawnDusk * 0.90);

    // Rayleigh & Mie physical sky scattering
    const float3 wavelengths = float3(0.18, 0.44, 1.0);
    color += float3(1.0, 0.48, 0.18) * dawnDusk * nearHorizon * pow(saturate(sunCos), 7.0) * 0.38;
    color += wavelengths * RayleighPhase(sunCos) * sunIntensity * (1.0 - exp(-airMass * 0.18)) * 0.13;
    color += sunColor * sunIntensity * MiePhase(sunCos, 0.77) * (0.046 + 0.105 * nearHorizon);
    color += float3(0.38, 0.56, 0.98) * moonIntensity * MiePhase(dot(ray, moonDir), 0.72) * 0.075;

    if (ray.y < 0.0) {
        const float below = 1.0 - exp(ray.y * 13.0);
        color = lerp(color, fogColor * float3(0.20, 0.24, 0.40), below);
    }
    return color;
}

float3 Atmosphere(float3 ray) {
    if (atmosPhase4Params.x <= 0.5) return AnalyticAtmosphere(ray);
    Texture2D<float4> sky = ResourceDescriptorHeap[204];
    SamplerState clampLut = SamplerDescriptorHeap[0];
    float3 scatter = sky.SampleLevel(clampLut, SkyViewUv(ray), 0).rgb;
    float3 palette = AnalyticAtmosphere(ray);
    float night = smoothstep(0.06, 0.85, starVisibility);
    float twilight = TwilightBand();
    float ground = smoothstep(0.025, -0.06, ray.y - sin(HorizonElevation()));
    float mixPalette = max(ground, 0.23 + 0.52 * max(night, twilight));
    float blue = smoothstep(0.03,0.6,ray.y)*smoothstep(0.12,0.45,sunDir.y);
    float3 daylight = scatter*lerp(float3(0.82,1.02,1.13),float3(0.52,0.83,1.16),blue);
    return lerp(daylight, palette, mixPalette) * (1-0.42*weatherParamsA.w);
}

float3 PhysicalAerial(float3 color, float3 worldPos, float dist) {
    Texture3D<float4> lut = ResourceDescriptorHeap[206];
    SamplerState clampLut = SamplerDescriptorHeap[0];
    float w = sqrt(saturate(dist / 32000.0));
    float4 air = lut.SampleLevel(clampLut, float3(VolumeScreenUv(worldPos), w), 0);
    return lerp(color, color*air.a + air.rgb, saturate(dist/7.8125));
}

float3 ForestCloudBank(float3 color, float3 ray, float maximumDistance) {
    const float rise = ray.y < 0.0 ? min(ray.y, -0.0001) : max(ray.y, 0.0001);
    const float low = (165.0 - cameraPos.y) / rise;
    const float high = (275.0 - cameraPos.y) / rise;
    const float start = max(0.0, min(low, high));
    const float end = min(maximumDistance, max(low, high));
    if (end <= start) return color;
    const float distance = lerp(start, end, 0.55);
    const float3 p = cameraPos + ray * distance;
    const float region = smoothstep(310.0, 570.0, p.z) * (1.0 - smoothstep(45.0, 250.0, p.x)) *
                         (1.0 - smoothstep(1250.0, 1950.0, length(p.xz)));
    if (region <= 0.001) return color;
    const float2 drift = windParams.w * float2(0.55, 0.22);
    const float cloud = Fbm3(float3((p.xz + drift) * float2(0.0052, 0.0090), p.y * 0.012));
    const float path = min(700.0, end - start);
    const float opacity = (1.0 - exp(-0.00105 * path * region * smoothstep(0.46, 0.74, cloud))) *
                          (1.0 - smoothstep(1750.0, 4700.0, distance)) * (1.0 - starVisibility * 0.74);
    const float3 mist = lerp(Atmosphere(normalize(float3(ray.x, 0.08, ray.z))),
                             float3(0.76, 0.86, 0.92), saturate(sunIntensity * 0.30));
    return lerp(color, mist, opacity);
}

float3 ForestFogColor(float3 dir) {
    const float day = saturate(sunIntensity * 0.5);
    float3 fogCol = lerp(float3(0.16, 0.30, 0.58), skyHorizonColor * 0.55, 0.20) * (0.30 + 0.70 * day)
                  + float3(0.05, 0.08, 0.16) * moonIntensity;
    fogCol += sunColor * sunIntensity * 0.10 * pow(saturate(dot(dir, sunDir)), 8.0);
    return fogCol;
}

float3 ForestInteriorFog(float3 color, float3 worldPos) {
    if (forestAtmos.x <= 0.001) return color;
    const float3 d = worldPos - cameraPos;
    const float dist = length(d);
    const float3 dir = d / max(dist, 0.01);
    const float h = max(0.0, worldPos.y - forestAtmos.z);
    const float density = forestAtmos.y * (0.60 + 0.80 * exp(-h / 14.0));
    const float T = exp(-dist * density * forestAtmos.x);
    return lerp(ForestFogColor(dir), color, T);
}

float3 ForestSkyVeil(float3 color, float3 dir) {
    if (forestAtmos.x <= 0.001) return color;
    return lerp(color, ForestFogColor(dir) * 1.25, 0.55 * forestAtmos.x);
}

float3 ApplyAerialPerspective(float3 color, float3 worldPos) {
    const float3 delta = worldPos - cameraPos;
    const float dist = length(delta);
    const float3 direction = delta / max(dist, 0.01);
    if (atmosPhase4Params.x > 0.5)
        return ApplyFroxelFog(PhysicalAerial(color, worldPos, dist), worldPos);
    const float averageY = max(0.0, (worldPos.y + cameraPos.y) * 0.5);
    const float lowMist = exp(-averageY * 0.011) * 0.30;
    const float3 horizonRay = normalize(float3(direction.x, max(0.018, direction.y * 0.64), direction.z));
    const float3 air = lerp(fogColor * 0.72, Atmosphere(horizonRay), 0.80);
    // Warm sunlit aerial scatter toward sun direction (signature Ghibli luminous distance haze!)
    const float sunGlow = pow(saturate(dot(direction, sunDir)), 4.0) * sunIntensity * 0.07;
    const float3 aerialTint = air + sunColor * sunGlow;
    float3 haze = lerp(aerialTint, color, exp(-dist * fogDensity * (0.62 + lowMist)));
    haze = ForestInteriorFog(haze, worldPos);
    return ApplyFroxelFog(ForestCloudBank(haze, direction, dist), worldPos);
}

float3 ApplyTerrainAerialPerspective(float3 color, float3 worldPos) {
    const float3 delta = worldPos - cameraPos;
    const float dist = length(delta);
    const float3 direction = delta / max(dist, 0.01);
    if (atmosPhase4Params.x > 0.5) {
        float3 aerial = PhysicalAerial(color, worldPos, dist);
        float melt = smoothstep(7200, 15000, dist);
        aerial = lerp(aerial, Atmosphere(normalize(float3(direction.x,max(0.006,direction.y),direction.z))), melt*melt);
        return ApplyFroxelFog(aerial, worldPos);
    }
    const float averageY = max(0.0, (worldPos.y + cameraPos.y) * 0.5);
    const float lowMist = exp(-averageY * 0.011) * 0.30;
    const float3 horizonRay = normalize(float3(direction.x, max(0.018, direction.y * 0.64), direction.z));
    const float3 air = lerp(fogColor * 0.72, Atmosphere(horizonRay), 0.80);
    const float sunGlow = pow(saturate(dot(direction, sunDir)), 4.0) * sunIntensity * 0.07;
    const float3 aerialTint = air + sunColor * sunGlow;

    const float peakFactor = smoothstep(90.0, 290.0, worldPos.y);
    const float slopeMid = lerp(0.76, 0.58, peakFactor);
    const float d1 = min(dist, 1500.0);
    const float d2 = max(0.0, min(dist, 6800.0) - 1500.0);
    const float d3 = max(0.0, dist - 6800.0);
    const float effDist = d1 + d2 * slopeMid + d3 * 1.15;
    float transmittance = exp(-effDist * fogDensity * (0.62 + lowMist));

    const float farMelt = smoothstep(7200.0, 11850.0, dist);
    transmittance *= (1.0 - farMelt * farMelt * 0.985);

    float3 hazeTarget = aerialTint;
    if (farMelt > 0.001) {
        const float3 farSky = Atmosphere(normalize(float3(direction.x, max(0.006, direction.y), direction.z)));
        hazeTarget = lerp(aerialTint, farSky, farMelt * 0.80);
    }
    float3 haze = lerp(hazeTarget, color, transmittance);
    haze = ForestInteriorFog(haze, worldPos);
    return ApplyFroxelFog(ForestCloudBank(haze, direction, dist), worldPos);
}

float3 WitchLanternLight(float3 worldPos, float3 normal) {
    const float3 offset = witchLanternPos - worldPos;
    const float d2 = dot(offset, offset);
    const float diffuse = saturate(dot(normal, offset * rsqrt(max(0.001, d2))));
    return float3(1.0, 0.52, 0.18) * witchLanternIntensity * (0.38 + 0.62 * diffuse) *
           (1.0 - smoothstep(16.0, 28.0, sqrt(d2))) / (1.0 + 0.18 * d2);
}

float3 LighthouseBeaconLight(float3 worldPos, float3 normal) {
    const float glow = lighthousePosAndGlow.w;
    if (glow <= 0.05) return 0.0;
    const float3 toWorld = worldPos - lighthousePosAndGlow.xyz;
    const float dist = length(toWorld);
    if (dist > 380.0 || dist < 1.0) return 0.0;
    const float3 dir = toWorld / dist;
    const float3 beamDir = normalize(lighthouseBeamDirAndNightGlow.xyz);
    const float cone = pow(saturate(dot(dir, beamDir)), 24.0);
    const float omni = exp(-dist * 0.022) * 0.35;
    const float facing = 0.35 + 0.65 * saturate(dot(normal, -dir));
    const float atten = (1.0 - smoothstep(180.0, 380.0, dist)) / (1.0 + 0.00018 * dist * dist);
    return float3(1.0, 0.74, 0.30) * glow * (cone * 3.4 + omni) * facing * atten;
}

// The cloud march and ground shadows sample the same 16,384 m periodic field.
float SharedCloudMacro(float2 xz) {
    Texture2D<float> cloudMacroTex = ResourceDescriptorHeap[71];
    return cloudMacroTex.SampleLevel(linearWrap, xz * (1.0 / 16384.0), 0.0);
}

float LandCloudShade(float3 worldPos) {
    const float2 drift = windParams.w * float2(1.0, 0.42);
    const float2 projXZ = worldPos.xz + sunDir.xz * (620.0 / max(0.22, sunDir.y)) + drift;
    const float cloud = SharedCloudMacro(projXZ);
    const float threshold = lerp(0.68, 0.56, cloudCoverage);
    const float shadow = smoothstep(threshold, threshold + 0.20, cloud);
    float analytic = lerp(1.0, 0.58, shadow * 0.76);
    if (atmosPhase4Params.z <= 0.5 || sunDir.y <= 0.001) return analytic;
    float2 plane = worldPos.xz + sunDir.xz * ((480.0-worldPos.y) / sunDir.y);
    float2 local = (plane-cloudShadowOrigin.xz)/cloudShadowOrigin.w;
    Texture2D<float2> shadowMap = ResourceDescriptorHeap[212];
    SamplerState shadowClamp = SamplerDescriptorHeap[0];
    float transmission = shadowMap.SampleLevel(shadowClamp,local*0.5+0.5,0).x;
    float interior = 1-smoothstep(0.84,1,max(abs(local.x),abs(local.y)));
    return lerp(analytic,transmission,interior*smoothstep(0.001,0.09,sunDir.y));
}

float StarLayer(float2 angular, float scale, float occurrence, float radius, float tag) {
    const float2 grid = angular * scale;
    const float3 rnd = Hash23(floor(grid) + tag);
    const float2 fromStar = frac(grid) - (0.28 + 0.44 * rnd.xy);
    const float pixel = max(length(ddx(grid)), length(ddy(grid)));
    const float size = radius * lerp(0.50, 1.45, rnd.y);
    const float spread = max(size, pixel * 0.65);
    const float coverage = exp(-dot(fromStar, fromStar) / max(0.000001, spread * spread));
    const float twinkle = 0.78 + 0.22 * sin(time * lerp(0.85, 3.1, rnd.z) + rnd.x * 71.0);
    return step(1.0 - occurrence, rnd.z) * coverage * min(1.0, size * size / (spread * spread)) *
           lerp(0.40, 2.40, rnd.x * rnd.x) * twinkle;
}

float3 NightSky(float3 ray) {
    if (starVisibility <= 0.001) return 0.0;
    const float above = smoothstep(0.01, 0.22, ray.y);
    const float nearMoon = smoothstep(0.92, 0.9995, dot(ray, moonDir)) * moonIntensity;
    const float2 angular = float2(atan2(ray.x, ray.z), asin(clamp(ray.y, -1.0, 1.0)));
    const float band = dot(ray, normalize(float3(0.52, 0.76, -0.26)));
    const float milkyWay = exp(-band * band * 24.0);
    const float nebula = Fbm3(ray * 14.0 + float3(1.5, 7.0, 2.0));
    const float dust = smoothstep(0.22, 0.74, nebula);
    float3 color = lerp(float3(0.028, 0.042, 0.105), float3(0.075, 0.062, 0.135), dust) * milkyWay * dust * 0.85;
    color += float3(0.36, 0.50, 0.82) * StarLayer(angular, 185.0, 0.16, 0.085, 17.0) *
             (0.28 + 0.72 * milkyWay * dust);
    color += float3(0.82, 0.88, 0.98) * StarLayer(angular, 105.0, 0.08, 0.068, 73.0);
    color += float3(1.00, 0.84, 0.58) * StarLayer(angular, 48.0, 0.085, 0.050, 129.0) * 1.65;
    return color * starVisibility * above * (1.0 - nearMoon * 0.92);
}

float3 CelestialDiscs(float3 ray) {
    const float sunAngle = length(ray - sunDir);
    const float sunDisk = 1.0 - smoothstep(0.0105, 0.0122, sunAngle);
    const float sunHalo = exp(-sunAngle * 27.0);
    const float diskTint = smoothstep(0.05, 0.56, sunDir.y);
    float3 color = sunIntensity * sunColor * (sunHalo * 0.45 +
                   sunDisk * lerp(float3(9.5, 6.2, 3.4), float3(12.5, 12.0, 11.2), diskTint));

    const float moonRadius = 0.029;
    const float moonAngle = length(ray - moonDir);
    const float moonHalo = exp(-moonAngle * 16.0) * 0.22 + exp(-moonAngle * 58.0) * 0.26;
    color += float3(0.72, 0.84, 1.0) * moonIntensity * moonHalo;
    if (moonAngle < moonRadius + 0.002) {
        const float3 right = normalize(cross(float3(0, 1, 0), moonDir));
        const float3 up = cross(moonDir, right);
        const float2 p = float2(dot(ray, right), dot(ray, up)) / moonRadius;
        const float limb = sqrt(saturate(1.0 - dot(p, p)));
        const float light = smoothstep(-0.08, 0.52, dot(float3(p, limb), float3(-0.38, 0.34, 0.86)));
        const float maria = Fbm3(float3(p * 3.5 + 13.2, limb * 1.8));
        const float tex = lerp(0.42, 1.0, smoothstep(0.25, 0.69, maria)) + Noise3(float3(p * 19.0, 3.0)) * 0.12;
        const float disk = 1.0 - smoothstep(moonRadius - 0.0012, moonRadius + 0.0012, moonAngle);
        color += float3(1.00, 0.96, 0.82) * moonIntensity * disk * light * tex * 3.6;
    }
    return color * smoothstep(-0.002, 0.005, ray.y);
}

#endif
