#include "Common/WeatherParticle.hlsli"
#include "Common/ClusterLights.hlsli"

struct Drop {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
    nointerpolation uint snow : TEXCOORD1;
};

Drop VSMain(uint vertex : SV_VertexID, uint id : SV_InstanceID) {
    StructuredBuffer<float4> particles = ResourceDescriptorHeap[234];
    float4 p = particles[id];
    Drop o = (Drop)0;
    o.snow = frac(p.w*57.17) < SnowFraction();
    o.uv = float2(vertex & 1,vertex >> 1)*2-1;
    float3 eye = cameraPos-p.xyz;
    float dist = max(.001,length(eye));
    float3 v = eye/dist;
    // Derive screen vertical from the view (some scenic cameras use world-up for cameraUp).
    float3 up = normalize(cross(cameraForward,cameraRight));
    float3 velocity = PrecipitationVelocity(p.w,o.snow);
    if(!o.snow) velocity -= witchVel*.28;
    float3 axis = normalize(velocity);
    float3 side = normalize(cross(v,axis)+1e-6);
    float tumble = time*(1.2+p.w)+50*p.w;
    float pixel = dist*tan(.5*fovY)*invScreenSize.y;
    float3 offset;
    if (o.snow) {
        float sn,cs;
        sincos(tumble,sn,cs);
        float2 flake = o.uv*float2(.6+.4*abs(cs),1);
        offset = (cameraRight*(cs*flake.x-sn*flake.y)+up*(sn*flake.x+cs*flake.y))
                 *max(pixel*1.5,.014+.026*p.w);
    } else {
        offset = side*o.uv.x*max(.008,pixel*1.1)+velocity*o.uv.y*(.014+.012*p.w);
    }
    o.clip = mul(float4(p.xyz+offset,1),viewProj);
    float3 light = ambientSkyColor*.55 + sunColor*sunIntensity*.32 + float3(.24,.32,.56)*moonIntensity;
    light += EvaluateClusteredLightsWorld(p.xyz,v,v,.35) + weatherParamsB.x*.5;
    float3 pigment = o.snow ? float3(.94,.98,1) : float3(.50,.66,.85);
    float fade = smoothstep(.65,2.6,dist)*(1-smoothstep(19,33,dist));
    float intensity = saturate(weatherParamsA.y+weatherParamsA.z);
    o.color = float4(pigment*(light+.22), fade*intensity*(o.snow ? .85 : .53));
    return o;
}

[earlydepthstencil]
ReactiveOutput PSMain(Drop input) {
    float2 uv = input.uv;
    float profile = input.snow ? 1-smoothstep(.18,1,dot(uv,uv)) :
        (1-smoothstep(.12,1,abs(uv.x)))*(1-smoothstep(.22,1,abs(uv.y)));
    float alpha = profile*input.color.a;
    return WithReactive(float4(input.color.rgb*alpha,alpha),alpha);
}
