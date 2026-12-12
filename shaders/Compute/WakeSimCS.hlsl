#include "Common/SharedCB.hlsli"

cbuffer WakePass : register(b1) {
    uint grassRead, oceanRead, grassWrite, oceanWrite;
    int2 deltaTexel;
    uint wakeMode;
    float secondsAgo;
}

static const int WakeSize = 512;

float4 ReadWake(Texture2D<float4> wake, int2 cell) {
    return all(cell >= 0) && all(cell < WakeSize) ? wake.Load(int3(cell, 0)) : 0.0;
}

float4 Neighbors(Texture2D<float4> wake, int2 cell) {
    return ReadWake(wake, cell + int2(-1, 0)) + ReadWake(wake, cell + int2(1, 0)) +
           ReadWake(wake, cell + int2(0, -1)) + ReadWake(wake, cell + int2(0, 1));
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    RWTexture2D<float4> nextGrass = ResourceDescriptorHeap[grassWrite];
    RWTexture2D<float4> nextOcean = ResourceDescriptorHeap[oceanWrite];
    if (wakeMode & 1) {
        nextGrass[id.xy] = 0.0;
        nextOcean[id.xy] = 0.0;
        return;
    }

    Texture2D<float4> grass = ResourceDescriptorHeap[grassRead];
    Texture2D<float4> ocean = ResourceDescriptorHeap[oceanRead];
    const int2 cell = int2(id.xy) + deltaTexel;
    const float4 g = ReadWake(grass, cell);
    const float4 w = ReadWake(ocean, cell);
    if (wakeMode & 2) {
        nextGrass[id.xy] = g;
        nextOcean[id.xy] = w;
        return;
    }

    const float stepTime = 1.0 / 60.0;
    const float2 world = wakeCenterXZ + ((float2(id.xy) + 0.5) / WakeSize - 0.5) * wakeWorldSize;
    const float2 rel = world - (witchPos.xz - witchVel.xz * secondsAgo);
    const float2 heading = witchForward.xz + float2(0.0, 0.0001);
    const float2 fwd = heading * rsqrt(max(0.00000001, dot(heading, heading)));
    const float2 right = float2(fwd.y, -fwd.x);
    const float along = dot(rel, fwd), side = dot(rel, right);
    const float speed = 0.35 + 0.85 * saturate(witchSpeed / 95.0);
    const float trick = saturate(hudParams.w);

    const float2 grassLap = Neighbors(grass, cell).xy - 4.0 * g.xy;
    float2 force = grassLap * 22.0 - 14.0 * g.xy - 2.4 * g.zw;
    if (wakeMode & 4) {
        const float ell = (along / 10.0) * (along / 10.0) + (side / 12.0) * (side / 12.0);
        const float influence = saturate(1.0 - ell);
        const float outward = clamp(side * 2.5, -1.0, 1.0);
        const float flutter = sin(along * 1.2 - time * 14.0) * trick;
        const float strength = 145.0 * influence * influence * speed * saturate(1.0 - witchAltitudeAGL / 18.0);
        force += strength * (right * (outward + flutter * 0.30) + fwd * (0.15 + flutter * 0.22));
    }
    const float2 velocity = g.zw + stepTime * force;
    const float2 bend = g.xy + stepTime * velocity;
    const float border = min(min(id.x, id.y), (WakeSize - 1) - max(id.x, id.y));
    const float sponge = lerp(0.58, 1.0, smoothstep(0.0, 28.0, border));
    nextGrass[id.xy] = float4(bend, velocity) * sponge;

    const float oceanLap = Neighbors(ocean, cell).x - 4.0 * w.x;
    // Damping the velocity preserves the wave equation's propagation speed.
    float h = w.x + (w.x - w.y + 0.22 * oceanLap) * 0.986;
    float foam = w.z * 0.984;
    float spray = w.w * 0.942;
    if (wakeMode & 8) {
        const float aft = max(0.0, -along);
        const float proximity = saturate(1.0 - witchAltitudeAGL / 15.0);
        const float radial2 = dot(rel, rel);
        const float pressure = exp(-radial2 / (3.2 * 3.2));
        const float pressureRim = exp(-radial2 / (5.6 * 5.6));
        const float ridgeOffset = abs(side) - (1.7 + 0.35 * aft);
        const float ridges = exp(-ridgeOffset * ridgeOffset / 0.49) *
                             exp(-aft * aft / 100.0) * (1.0 - smoothstep(-0.7, 2.2, along));
        const float ribbon = exp(-side * side / 0.54 - aft * aft / 39.0) *
                             (1.0 - smoothstep(-1.8, 0.8, along));
        // Balance the broad upwash against the pressure dip and pulse the impulse to shed rings.
        const float pulse = 0.79 + 0.21 * cos((time - secondsAgo) * 21.0);
        const float stamp = (-pressure * 0.026 + pressureRim * 0.0085 + ridges * 0.012) *
                            speed * proximity * pulse;
        h = clamp(h + stamp * (1.0 + 0.32 * trick), -0.83, 0.62);
        foam = max(foam, saturate((ribbon * 1.26 + ridges * 0.50) * speed * proximity));
        spray = max(spray, saturate((ridges + pressure * 0.48) * speed * proximity));
    }
    foam = max(foam, smoothstep(0.14, 0.36, abs(oceanLap)) * 0.28);
    nextOcean[id.xy] = float4(h, w.x, foam, spray) * sponge;
}
