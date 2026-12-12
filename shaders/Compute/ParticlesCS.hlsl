#include "Common/SharedCB.hlsli"
#include "Common/Noise.hlsli"
#include "Common/WorldField.hlsli"

cbuffer ParticlePass : register(b1) { uint particleSlot, particleCount, resetParticles; }

struct Particle {
    float3 pos; float age;
    float3 vel; float life;
    float4 color;
    float size; uint kind; float spin; float seed;
};

// Only wake spray survives the port conversion. At cruising altitude the
// precipitation system supplies all visible atmospheric motion.
Particle Spawn(uint id, uint cycle, bool initial) {
    Particle p=(Particle)0;
    p.kind=2;
    uint key=id*0x9e3779b9u + cycle*0x85ebca6bu;
    float4 seed=float4(HashBits(key+uint4(0,104729,104743,104759))>>8)/16777216.0;
    p.seed=seed.w;
    p.life=.12+.3*seed.z;
    if(witchAltitudeAGL>13 || witchSpeed<6 || id>=4096) return p;
    float3 heading=normalize(float3(witchForward.x,0,witchForward.z+.0001));
    float3 right=float3(heading.z,0,-heading.x);
    float side=seed.y>.5?1:-1;
    float2 xz=witchPos.xz-heading.xz*(1+seed.x*6)+right.xz*side*(1.2+seed.w*2);
    if(SampleIslandHeight(xz)>.5) return p;
    float pressure=saturate((13-witchAltitudeAGL)*.10)*saturate(witchSpeed/50);
    p.pos=float3(xz.x,.26+seed.y*.72,xz.y);
    p.vel=right*side*(2+6*pressure)-heading*(seed.w*1.8);
    p.vel.y=pressure*(2+5*seed.z);
    p.life=lerp(.33,1.10,seed.z);
    p.age=initial?p.life*seed.x:0;
    p.size=lerp(.017,.120,seed.w);
    p.color=float4(.64,.86,1,pressure*.32);
    p.spin=seed.x*2-1;
    return p;
}

[numthreads(128, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    if (id.x >= particleCount) return;
    RWStructuredBuffer<Particle> particles = ResourceDescriptorHeap[particleSlot];
    if (resetParticles != 0) {
        particles[id.x] = Spawn(id.x, 0, true);
        return;
    }

    Particle p = particles[id.x];
    p.age += dt;
    if (p.age >= p.life || (p.size > 0.0 && distance(p.pos, cameraPos) > 158.0)) {
        particles[id.x] = Spawn(id.x, uint(time * 60.0) + 1, false);
        return;
    }
    if (p.size <= 0.0) {
        particles[id.x] = p;
        return;
    }

    const float3 ambient = float3(1.9, 0.03, 0.82) * (0.70 + 0.65 * windEnergy);
    const float drift = time * (1.45 + p.seed) + p.seed * 32.0 + dot(p.pos.xz, float2(0.11, 0.062));
    float3 target = ambient + float3(sin(drift), 0.45 * cos(drift * 1.11), cos(drift));
    if (p.kind == 3) target *= 0.48;
    const float3 heading = normalize(witchForward + float3(0, 0, 0.0001));
    const float3 right = normalize(float3(heading.z + 0.0001, 0.0, -heading.x));
    const float3 relative = p.pos - witchPos;
    const float along = dot(relative, heading);
    const float side = dot(relative, right);
    const float wing = side < 0.0 ? -1.0 : 1.0;
    const float3 radial = relative - heading * along - right * (wing * 2.1) + float3(0, 1.1, 0);
    const float envelope = (1.0 - smoothstep(9.0, 22.0, length(relative))) *
                           (1.0 - smoothstep(0.1, 5.0, along));
    const float cappedSpeed = min(witchSpeed, 240.0);
    const float swirl = (17.0 + 0.16 * cappedSpeed + hudParams.w * 10.0) / (1.8 + dot(radial, radial));
    target += envelope * (cross(heading, radial) * (wing * swirl) + float3(0, 1.4, 0) -
                         heading * (1.1 + 0.028 * cappedSpeed));
    p.vel += (target - p.vel) * (dt * (p.kind == 2 ? 0.78 : 1.44));
    p.vel.y -= dt * (p.kind == 2 ? 6.3 : p.kind == 1 ? 1.7 : p.kind == 0 ? 0.85 : 0.0);
    p.pos += p.vel * dt;
    if (p.kind == 2 && p.pos.y < -0.42) p.age = p.life;
    particles[id.x] = p;
}
