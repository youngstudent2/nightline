#include "Common/AtmosphereMapping.hlsli"

SamplerState clampLut : register(s0);
static const float3 betaR = float3(0.005802, 0.013558, 0.033100);
static const float3 betaO = float3(0.000650, 0.001881, 0.000085);
static const float inv4Pi = 0.079577472;

struct Medium { float3 rayleigh, extinction; float mie; };
Medium Air(float height, float aerosol) {
    height = max(0, height);
    Medium m;
    m.rayleigh = betaR * exp(-height / 8);
    float dust = exp(-height / 1.2) * aerosol;
    m.mie = 0.003996 * dust;
    m.extinction = m.rayleigh + 0.00440 * dust + betaO * saturate(1 - abs(height - 25) / 15);
    return m;
}

float TopDistance(float r, float mu) {
    float b = r * mu;
    return max(0, -b + sqrt(max(0, b*b + (AtmosphereRadiusKm-r)*(AtmosphereRadiusKm+r))));
}

float GroundDistance(float r, float mu) {
    float b = r * mu;
    float d = b*b - (r-PlanetRadiusKm)*(r+PlanetRadiusKm);
    return b < 0 && d >= 0 ? -b - sqrt(d) : 1e6;
}

// Distance-to-boundary parameterization resolves long, nearly tangent paths.
float2 TransUv(float r, float mu) {
    float H = sqrt((AtmosphereRadiusKm-PlanetRadiusKm)*(AtmosphereRadiusKm+PlanetRadiusKm));
    float rho = sqrt(max(0,(r-PlanetRadiusKm)*(r+PlanetRadiusKm)));
    float dMin = AtmosphereRadiusKm-r;
    return saturate(float2((TopDistance(r,mu)-dMin)/max(1e-4,rho+H-dMin),rho/H));
}
float3 ToLight(float r, float mu) {
    Texture2D<float4> lut = ResourceDescriptorHeap[200];
    float visible = step(-sqrt(saturate(1 - (PlanetRadiusKm/r)*(PlanetRadiusKm/r))), mu);
    return lut.SampleLevel(clampLut,TransUv(r,mu),0).rgb * visible;
}

[numthreads(8,8,1)]
void TransmittanceCS(uint3 id : SV_DispatchThreadID) {
    float2 uv = (id.xy + 0.5) / float2(256,64);
    float H = sqrt(100 * (AtmosphereRadiusKm+PlanetRadiusKm));
    float rho = H * uv.y;
    float r = sqrt(PlanetRadiusKm*PlanetRadiusKm+rho*rho);
    float d = lerp(AtmosphereRadiusKm-r,rho+H,uv.x);
    float mu = clamp(((AtmosphereRadiusKm-r)*(AtmosphereRadiusKm+r)-d*d)/(2*r*d), -1, 1);
    float3 depth = 0;
    [loop] for (uint i=0; i<40; ++i) {
        float t = d * (i+0.5)/40;
        depth += Air(sqrt(r*r + t*(2*r*mu+t))-PlanetRadiusKm,1).extinction;
    }
    RWTexture2D<float4> outLut = ResourceDescriptorHeap[201];
    outLut[id.xy] = float4(exp(-depth * (d/40)),1);
}

[numthreads(8,8,1)]
void MultiScatterCS(uint3 id : SV_DispatchThreadID) {
    float2 uv = (id.xy+0.5)/32;
    float r = PlanetRadiusKm+100*uv.y*uv.y;
    float lightMu = 2*uv.x-1;
    float3 light = float3(sqrt(saturate(1-lightMu*lightMu)),lightMu,0);
    float3 lum = 0, response = 0;
    [loop] for (uint j=0; j<64; ++j) {
        float y = 1-2*(j+0.5)/64;
        float phi = j*2.39996323;
        float3 ray = float3(cos(phi)*sqrt(1-y*y),y,sin(phi)*sqrt(1-y*y));
        float ground = GroundDistance(r,y);
        float ds = min(TopDistance(r,y),ground)/12;
        float3 tr = 1;
        [loop] for (uint k=0; k<12; ++k) {
            float3 p = float3(0,r,0)+ray*((k+0.5)*ds);
            float radius = length(p);
            Medium m = Air(radius-PlanetRadiusKm,1);
            float3 stepT = exp(-m.extinction*ds);
            float3 integral = tr*(1-stepT)/max(m.extinction,1e-8)*(m.rayleigh+m.mie);
            lum += integral * ToLight(radius,dot(p,light)/radius) * inv4Pi;
            response += integral;
            tr *= stepT;
        }
        if (ground < 1e5) {
            float mu = dot(normalize(float3(0,r,0)+ray*ground),light);
            lum += tr * (0.22 / 3.14159) * saturate(mu) * ToLight(PlanetRadiusKm+0.001,mu);
        }
    }
    RWTexture2D<float4> result = ResourceDescriptorHeap[203];
    result[id.xy] = float4(lum/max(0.01,64-response),1);
}

float3 LightSource(Medium m, float r, float mu, float cosine, float g) {
    Texture2D<float4> multi = ResourceDescriptorHeap[202];
    float3 isotropic = multi.SampleLevel(clampLut,float2(mu*0.5+0.5,sqrt(saturate((r-PlanetRadiusKm)/100))),0).rgb;
    float miePhase = inv4Pi*(1-g*g)*pow(max(0.001,1+g*g-2*g*cosine),-1.5);
    float3 single = m.rayleigh*(0.75*inv4Pi*(1+cosine*cosine)) + m.mie*miePhase;
    return single*ToLight(r,mu) + (m.rayleigh+m.mie)*isotropic;
}

void ScatterSegment(float3 ray, float r0, float start, float end, inout float3 sum, inout float3 tr) {
    float3 p = float3(0,r0,0)+ray*((start+end)*0.5);
    float r = length(p);
    float aerosol = 1 + 1.8*weatherParamsA.w + 0.12*saturate((fogDensity-0.00018)*6000);
    Medium m = Air(r-PlanetRadiusKm,aerosol);
    float3 up = p/r;
    float3 source = LightSource(m,r,dot(up,sunDir),dot(ray,sunDir),0.80) *
                    float3(1.0,0.97,0.93)*sunIntensity*3.1;
    if (moonIntensity > 0.005)
        source += LightSource(m,r,dot(up,moonDir),dot(ray,moonDir),0.8)*float3(0.22,0.33,0.64)*moonIntensity;
    float ds = end-start;
    float3 stepT = exp(-m.extinction*ds);
    sum += tr * source * min(ds,(1-stepT)/max(m.extinction,1e-9));
    tr *= stepT;
}

[numthreads(8,8,1)]
void SkyViewCS(uint3 id : SV_DispatchThreadID) {
    if (id.y >= 108) return;
    float3 ray = SkyViewDirection((id.xy+0.5)/float2(192,108));
    float r = ViewRadius();
    float len = min(TopDistance(r,ray.y),GroundDistance(r,ray.y));
    float3 tr = 1, sum = 0;
    float start = 0;
    [loop] for (uint i=1; i<=24; ++i) {
        float t = i/24.0;
        float end = t*t*len;
        ScatterSegment(ray,r,start,end,sum,tr);
        start = end;
    }
    RWTexture2D<float4> result = ResourceDescriptorHeap[205];
    result[id.xy] = float4(sum,1);
}

[numthreads(8,8,1)]
void AerialPerspectiveCS(uint3 id : SV_DispatchThreadID) {
    float3 ray = normalize(FrustumVector((id.xy+0.5)/32));
    float r = ViewRadius();
    float limit = min(TopDistance(r,ray.y),GroundDistance(r,ray.y));
    float3 sum = 0, tr = 1;
    float start = 0;
    RWTexture3D<float4> result = ResourceDescriptorHeap[207];
    [loop] for (uint z=0; z<32; ++z) {
        float end = min(limit,(z+0.5)*(z+0.5)/32);
        ScatterSegment(ray,r,start,end,sum,tr);
        result[uint3(id.xy,z)] = float4(sum,dot(tr,1.0/3.0));
        start = end;
    }
}
