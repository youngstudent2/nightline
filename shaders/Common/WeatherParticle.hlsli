#ifndef WW_WEATHER_PARTICLE
#define WW_WEATHER_PARTICLE
#include "Common/SharedCB.hlsli"
float SnowFraction() { return weatherParamsA.z / max(.0001,weatherParamsA.y+weatherParamsA.z); }
float3 PrecipitationVelocity(float seed, bool snow) {
    float phase = time*(1+seed)+seed*63;
    float wind = weatherParamsB.z;
    if (snow) return float3(.085*wind+sin(phase)*.65,-.85-seed*.8,.038*wind+cos(phase*.82)*.52);
    return float3(.32*wind,-14-seed*5,.14*wind);
}
#endif
