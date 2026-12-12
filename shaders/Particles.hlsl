#include "Common/SharedCB.hlsli"
#include "Common/FroxelFog.hlsli"

cbuffer ParticleDraw : register(b1) { uint particleSlot; }

struct Particle {
    float3 pos; float age;
    float3 vel; float life;
    float4 color;
    float size; uint kind; float spin; float seed;
};
struct Mote {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
    nointerpolation uint kind : TEXCOORD1;
};

Mote VSMain(uint vertex : SV_VertexID, uint id : SV_InstanceID) {
    StructuredBuffer<Particle> particles = ResourceDescriptorHeap[particleSlot];
    const Particle p = particles[id];
    Mote o = (Mote)0;
    const float distanceToEye = length(p.pos - cameraPos);
    if ((p.kind != 3 && distanceToEye < 2.4) || p.size <= 0.0 || p.age >= p.life || (p.kind == 3 && starVisibility <= 0.15)) {
        o.clip = float4(0, 0, -1, 1);
        return o;
    }
    const float2 corner = float2((vertex & 1) * 2, (vertex >> 1) * 2) - 1.0;
    o.uv = corner;
    o.kind = p.kind;
    o.clip=mul(float4(p.pos+(cameraRight*corner.x*.69+cameraUp*corner.y*1.25)*p.size,1),viewProj);
    float3 tint=ambientSkyColor*.55 + sunColor*sunIntensity*.5 + float3(.18,.42,.61)*moonIntensity;
    float fade=smoothstep(0,.11,p.age)*smoothstep(0,.25,p.life-p.age);
    o.color=float4(p.color.rgb*tint,p.color.a*fade);
    if (atmosPhase4Params.y > 0.5) o.color.rgb *= lerp(1,SampleFroxelFog(p.pos).a,0.7);
    return o;
}

[earlydepthstencil]
ReactiveOutput PSMain(Mote input) {
    const float2 uv = input.uv;
    const float radius = length(uv);
    float3 color=input.color.rgb;
    float alpha = exp(-6.5*radius*radius)*(1-smoothstep(.79,1,radius));
    alpha *= input.color.a;
    return WithReactive(float4(color * alpha, alpha), alpha);
}
