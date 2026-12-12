#ifndef WW_ATMOSPHERE_MAPPING
#define WW_ATMOSPHERE_MAPPING
#include "Common/SharedCB.hlsli"

static const float PlanetRadiusKm = 6360.0;
static const float AtmosphereRadiusKm = 6460.0;
static const float HalfPi = 1.570796327;
float ViewRadius() { return PlanetRadiusKm + clamp(cameraPos.y * 0.001, 0.01, 99.9); }

float HorizonElevation() {
    return -acos(PlanetRadiusKm / ViewRadius());
}

float2 SunHorizontal() {
    return dot(sunDir.xz, sunDir.xz) > 1e-8 ? normalize(sunDir.xz) : float2(1, 0);
}

float2 SkyViewUv(float3 ray) {
    float horizon = HorizonElevation();
    float elevation = asin(clamp(ray.y, -1, 1)) - horizon;
    float v = sign(elevation) * sqrt(abs(elevation) / (HalfPi - sign(elevation) * horizon));
    float2 axis = SunHorizontal();
    float az = atan2(dot(ray.xz,float2(-axis.y,axis.x)),dot(ray.xz,axis)+1e-10);
    return float2(az / (4*HalfPi) + 0.5, 0.5 + 0.5*v);
}

float3 SkyViewDirection(float2 uv) {
    float v = 2 * uv.y - 1;
    float horizon = HorizonElevation();
    float elevation = horizon + v * abs(v) * (HalfPi - sign(v) * horizon);
    float2 axis = SunHorizontal();
    float az = (uv.x-0.5)*4*HalfPi;
    float2 xz = cos(elevation) * (axis*cos(az) + float2(-axis.y, axis.x)*sin(az));
    return float3(xz.x, sin(elevation), xz.y);
}

float3 FrustumVector(float2 uv) {
    float2 screen = (uv * float2(2,-2) + float2(-1,1)) * tan(fovY * 0.5);
    return cameraForward + cameraRight * (screen.x * aspect) + cameraUp * screen.y;
}

float2 VolumeScreenUv(float3 p) {
    float4 clip = mul(float4(p,1), viewProjNoJitter);
    return clip.xy / max(clip.w, 1e-4) * float2(0.5,-0.5) + 0.5;
}
#endif
