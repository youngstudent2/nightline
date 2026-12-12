#ifndef WW_STYLIZED_LIGHTING
#define WW_STYLIZED_LIGHTING
#include "Common/DdgiSample.hlsli"
#include "Common/ClusterLights.hlsli"

struct StyleSurface {
    float3 albedo, n, p, v;
    float shadow, ao, softness, bandJitter, rimScale, specular, roughness;
};

float StyleLuma(float3 c) {
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float3 StyleShadeAlbedo(float3 a) {
    const float l = StyleLuma(a);
    return max(0.0, lerp(l.xxx, a, 1.18)) * paletteShadowTint.rgb;
}

float3 StyleAmbient(float3 p, float3 n, float3 v) {
    float3 ambient = lerp(ambientGroundColor, ambientSkyColor, n.y * 0.5 + 0.5);
    if (rtPhase3Params.x > 0.5) {
        float4 gi = SampleClipmapDdgi(p,n,v);
        ambient = lerp(ambient, gi.rgb * rtPhase3Params.w, gi.a * 0.65);
    }
    return ambient * paletteFill.rgb * paletteFill.w;
}

// The portrait uses its own three-tone ramp. Preserve the ramp and apply its
// environment lighting as a gentle exposure/chroma change proportional to the cel color.
float3 StyleCelEnvironment(float3 color, float3 p, float3 n, float3 v, float roughness) {
    float3 analytic = lerp(ambientGroundColor, ambientSkyColor, n.y * 0.5 + 0.5) * paletteFill.rgb * paletteFill.w;
    float3 delta = (StyleAmbient(p,n,v) - analytic) * 0.42;
    delta += EvaluateClusteredLightsWorld(p,n,v,roughness);
    return color * (1 + clamp(delta, -0.24, 1.15));
}

float3 StylizedLight(StyleSurface s) {
    const float ndl = dot(s.n, sunDir);
    const float band = smoothstep(lerp(-0.03, -0.30, s.softness), lerp(0.09, 0.45, s.softness), ndl + s.bandJitter);
    const float lit = band * s.shadow * LandCloudShade(s.p);
    const float3 ambient = StyleAmbient(s.p,s.n,s.v) * s.ao;
    const float3 key = sunColor * sunIntensity * paletteKey.rgb * paletteKey.w;
    float3 c = lerp(StyleShadeAlbedo(s.albedo) * ambient, s.albedo * (ambient + key), lit);
    c += s.albedo * key * s.softness * pow(saturate(dot(-s.v, sunDir)), 3.0) * (1.0 - saturate(ndl)) * 0.45 * s.shadow;
    const float ndv = saturate(dot(s.n, s.v));
    c += key * paletteRim.rgb * paletteRim.w * s.rimScale * pow(1.0 - ndv, 4.0) * (0.35 + 0.65 * lit) * 0.25;
    const float3 h = normalize(sunDir + s.v + float3(0.0, 0.0001, 0.0));
    c += key * s.specular * pow(saturate(dot(s.n, h)), lerp(80.0, 12.0, s.roughness)) * lit;
    c += s.albedo * moonIntensity * float3(0.28, 0.42, 0.80) * (0.25 + 0.5 * saturate(dot(s.n, moonDir)));
    return c + s.albedo * EvaluateClusteredLightsWorld(s.p,s.n,s.v,s.roughness);
}

#endif
