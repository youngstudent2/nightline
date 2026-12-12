#include "Common/SharedCB.hlsli"

static const uint N = 256;
static const float Tau = 6.28318530718;
static const float G = 9.81, Km = 370.0, Fetch = 60000.0;
#include "Common/OceanCascades.hlsli"
static const float Edges[4] = {Tau/256, Tau/9, Tau/1.6, Tau*128/14};
groupshared float4 gsA[256], gsB[256];

uint Hash(uint i) {
    i ^= i >> 16; i *= 0x7feb352du;
    i ^= i >> 15; i *= 0x846ca68bu;
    return i ^ (i >> 16);
}
float Uniform(uint i) { return ((Hash(i) >> 8) + .5) / 16777216.; }
float Omega(float k) { return sqrt(G*k*(1+k*k/(Km*Km))); }
float2 InitialMode(uint2 index, uint cascade) {
    float dk = Tau / CascadeLength[cascade];
    float2 kvec = (int2(index)-128) * dk;
    float k = length(kvec);
    if (k < Edges[cascade] || k >= Edges[cascade+1]) return 0;
    float wind = max(1, weatherParamsB.z);
    float omega = Omega(k), peak = 22 * pow(G*G/(wind*Fetch), 1./3.);
    float ratio = omega / peak;
    float sigma = ratio < 1 ? .07 : .09;
    float delta = (ratio-1)/sigma;
    float alpha = .076 * pow(wind*wind/(G*Fetch), .22);
    float spectral = alpha * G*G / pow(omega,5) * exp(-1.25/pow(ratio,4)) * pow(3.3,exp(-.5*delta*delta));
    // Hasselmann frequency-dependent spreading; cos(theta/2)^(2s).
    float s = ratio < 1 ? 6.97*pow(ratio,4.06) : 9.77*pow(ratio,-2.33-1.45*(wind*peak/G-1.17));
    float halfCosSq = saturate(.5-.5*dot(kvec/k, ToCascade(normalize(float2(.92,.39)),cascade)));
    // Gamma(s+1)/Gamma(s+1/2) via recurrence and Stirling at s+2.
    float u = s+2;
    float norm = sqrt(u)*(1+.125/u+.0078125/(u*u))*(s+.5)*(s+1.5)/((s+1)*(s+2));
    float directional = norm/3.5449077 * pow(max(1e-12,halfCosSq),s);
    float derivative = G*(1+3*k*k/(Km*Km))/(2*omega);
    float variance = spectral * directional * derivative/k * dk*dk;
    uint seed = index.x + N*(index.y + N*cascade);
    float sn, cs;
    sincos(Tau*Uniform(2*seed+1),sn,cs);
    // The two evolved conjugate terms share the band energy. N^2 converts to DFT units.
    return (N*N) * sqrt(-.5*variance*log(Uniform(2*seed))) * float2(cs,sn);
}

[numthreads(8,8,1)]
void InitSpectrumCS(uint3 id : SV_DispatchThreadID) {
    RWTexture2DArray<float4> spectrum = ResourceDescriptorHeap[221];
    float2 opposite = InitialMode((N-id.xy) & (N-1),id.z);
    spectrum[id] = float4(InitialMode(id.xy,id.z),opposite.x,-opposite.y);
}

float2 ComplexMul(float2 a,float2 b) { return float2(a.x*b.x-a.y*b.y,a.x*b.y+a.y*b.x); }

// One entire line per workgroup; both packed complex fields share a twiddle.
float4 InverseLine(float4 value, uint lane) {
    gsA[lane] = value;
    GroupMemoryBarrierWithGroupSync();
    [unroll] for (uint stage=0; stage<8; ++stage) {
        uint span = 1u << stage, j = lane & (span-1);
        uint base = (lane >> (stage+1))*span+j;
        float sn, cs;
        sincos((Tau*.5)*j/span,sn,cs);
        float2 twiddle = float2(cs,sn) * ((lane & span) ? -1 : 1);
        float4 even = (stage & 1) ? gsB[base] : gsA[base];
        float4 odd = (stage & 1) ? gsB[base+128] : gsA[base+128];
        float4 sum = even + float4(ComplexMul(odd.xy,twiddle),ComplexMul(odd.zw,twiddle));
        if (stage & 1) gsA[lane] = sum;
        else gsB[lane] = sum;
        GroupMemoryBarrierWithGroupSync();
    }
    return gsA[lane]/N;
}

[numthreads(256,1,1)]
void FftHorizontalCS(uint lane : SV_GroupIndex, uint3 group : SV_GroupID) {
    Texture2DArray<float4> spectrum = ResourceDescriptorHeap[220];
    RWTexture2DArray<float4> ping = ResourceDescriptorHeap[223];
    uint3 id = uint3(lane,group.yz);
    float2 kvec = (int2(id.xy)-128)*(Tau/CascadeLength[id.z]);
    float k = length(kvec);
    float4 h0 = spectrum[id];
    float sn,cs;
    sincos(Omega(k)*time,sn,cs);
    float2 h = ComplexMul(h0.xy,float2(cs,sn))+ComplexMul(h0.zw,float2(cs,-sn));
    float2 ih = float2(-h.y,h.x);
    float2 dir = kvec / max(k,.0001);
    float4 fields[4] = {float4(h,-ih*dir.x),float4(-ih*dir.y,ih*kvec.x),
                        float4(ih*kvec.y,h*kvec.x*dir.x),float4(h*kvec.y*dir.y,h*kvec.x*dir.y)};
    [unroll] for (uint pair=0; pair<4; ++pair)
        ping[uint3(id.xy,id.z*4+pair)] = InverseLine(fields[pair],lane);
}

[numthreads(256,1,1)]
void FftVerticalPackCS(uint lane : SV_GroupIndex, uint3 group : SV_GroupID) {
    Texture2DArray<float4> ping = ResourceDescriptorHeap[222];
    RWTexture2DArray<float4> displacement = ResourceDescriptorHeap[227];
    RWTexture2DArray<float4> slopes = ResourceDescriptorHeap[229];
    uint3 id = uint3(group.y,lane,group.z);
    float signFlip = ((id.x+id.y)&1) ? -1 : 1;
    float2 fields[4];
    [unroll] for (uint pair=0; pair<4; ++pair)
        fields[pair] = InverseLine(ping[uint3(id.xy,id.z*4+pair)],lane).xz*signFlip;
    float chop = weatherParamsB.w;
    float crossTerm = chop*fields[3].y;
    float jacobian = (1+chop*fields[2].y)*(1+chop*fields[3].x)-crossTerm*crossTerm;
    displacement[id] = float4(chop*fields[0].y,fields[0].x,chop*fields[1].x,saturate((1-jacobian)*1.25));
    slopes[id] = float4(fields[1].y,fields[2],fields[3].x);
}
