#include "Common/SharedCB.hlsli"
#include "Common/Noise.hlsli"

// Generates a seamless tileable 256x256 R16G16B16A16_FLOAT ocean wave spectrum tile:
//   x = wave height H (meters)
//   y = dH/dx (dimensionless surface slope along +X)
//   z = dH/dz (dimensionless surface slope along +Z)
//   w = Jacobian crest folding [0..1] (constructive breaking peaks -> whitecaps & SSS)
//
// Reserved bindless descriptor slots:
//   52 = SRV_OceanSpectrum
//   53 = UAV_OceanSpectrum
// Dispatch: [numthreads(8, 8, 1)] -> Dispatch(32, 32, 1) for 256x256.
cbuffer OceanSpectrumPass : register(b1) {
    uint spectrumWriteSlot; // UAV_OceanSpectrum (53; falls back to 53u if 0)
    float tileWorldSize;    // Physical tile span in meters (default 128.0)
    float windSpeed;        // Ocean wind speed in m/s (default 12.0)
    float choppiness;       // Horizontal displacement choppiness lambda (default 1.35)
}

static const uint SpectrumRes = 256u;
static const uint ModeCount = 128u;
static const float SpecPi = 3.14159265359;
static const float SpecTwoPi = 6.28318530718;
static const float Gravity = 9.81;

// Explicit 16 unique low-frequency integer wavevectors (shell 0: primary directional swells)
static const int2 Shell0Modes[16] = {
    int2( 1,  0), int2( 1,  1), int2( 0,  1), int2(-1,  1),
    int2(-1,  0), int2(-1, -1), int2( 0, -1), int2( 1, -1),
    int2( 2,  1), int2( 1,  2), int2(-1,  2), int2(-2,  1),
    int2(-2, -1), int2(-1, -2), int2( 1, -2), int2( 2, -1)
};

// Threadgroup-shared precomputed Phillips wave modes (128 * 36 bytes = 4.5 KiB)
groupshared float4 gsModeA[ModeCount]; // (kx, kz, amp, phase)
groupshared float4 gsModeB[ModeCount]; // (amp*kx, amp*kz, lam*kx*kx/k*amp, lam*kz*kz/k*amp)
groupshared float  gsModeC[ModeCount]; // (lam*kx*kz/k*amp)

void InitWaveMode(uint idx, float L, float V, float lambda) {
    // Dominant coastal ocean wind aligned with cloud drift & primary swells
    const float2 windDir = normalize(float2(0.86, 0.51));
    const float dk = SpecTwoPi / L;
    const float dk2 = dk * dk;

    // Deterministic high-quality hash per mode
    const uint4 h = HashBits(idx * 0x9e3779b9u + uint4(17u, 53u, 97u, 131u));
    const float4 u = (float4(h >> 8) + 0.5) / 16777216.0;

    int2 mn;
    float shellAreaCells;
    if (idx < 16u) {
        mn = Shell0Modes[idx];
        // Shell 0 covers lattice annulus r in [0.5, 2.55] (~20 grid cells / 16 modes)
        shellAreaCells = 1.22;
    } else {
        // 7 logarithmically-spaced radial shells (16 stratified azimuthal bins each)
        const uint shell = (idx - 16u) >> 4u; // 0..6
        const uint azim  = (idx - 16u) & 15u; // 0..15
        const float rLo = 2.55 * pow(1.50, float(shell));
        const float rHi = rLo * 1.50;
        const float theta = (float(azim) + 0.18 + 0.64 * u.x) * (SpecTwoPi / 16.0) + float(shell) * 0.4173;
        const float rad = sqrt(lerp(rLo * rLo, rHi * rHi, u.y));
        float sT, cT;
        sincos(theta, sT, cT);
        mn = int2(round(rad * cT), round(rad * sT));
        if (mn.x == 0 && mn.y == 0) mn.x = 1;
        shellAreaCells = (rHi * rHi - rLo * rLo) * SpecPi / 16.0;
    }

    // Exact integer wavenumber guarantees 100% seamless periodic tiling over 256x256
    const float2 kVec = float2(mn) * dk;
    const float k2 = max(1e-6, dot(kVec, kVec));
    const float k = sqrt(k2);
    const float2 kHat = kVec / k;

    // Phillips directional ocean wave spectrum:
    //   P(k) = A * exp(-1 / (k * Lw)^2) / k^4 * directional(k, w) * exp(-k^2 * l^2)
    const float Lw = (V * V) / Gravity;
    const float kDotW = dot(kHat, windDir);
    // Realistic wind fetch: strong downwind swells, gentle cross-wave spread, damped counter-waves
    const float align = abs(kDotW);
    const float dirSpread = (0.16 + 0.84 * align * align) * (kDotW >= 0.0 ? 1.0 : 0.24);
    const float lSmall = (L / float(SpectrumRes)) * 1.35; // Suppress sub-texel capillary aliasing
    const float phillipsA = 0.0040;
    const float phillips = phillipsA * (exp(-1.0 / max(1e-5, k2 * Lw * Lw)) / (k2 * k2)) *
                           dirSpread * exp(-k2 * lSmall * lSmall);

    // Rayleigh-distributed complex spectral amplitude (clamped gently for clean visual stability)
    const float rayleigh = sqrt(-2.0 * log(max(0.02, u.z))) * 0.70710678;
    const float amp = sqrt(max(0.0, phillips * shellAreaCells * dk2)) * rayleigh;

    // Deep-water gravity-capillary dispersion relation: omega(k) = sqrt(g * |k| * (1 + k^2 / km^2))
    const float km = 370.0;
    const float omega = sqrt(Gravity * k * (1.0 + k2 / (km * km)));
    // Precision-safe wrapped temporal phase (zero float drift over long play sessions)
    const float phase = (u.w - frac(omega * time / SpecTwoPi)) * SpecTwoPi;

    const float invK = 1.0 / k;
    const float lamAmpInvK = lambda * amp * invK;

    gsModeA[idx] = float4(kVec.x, kVec.y, amp, phase);
    gsModeB[idx] = float4(amp * kVec.x, amp * kVec.y,
                          lamAmpInvK * kVec.x * kVec.x,
                          lamAmpInvK * kVec.y * kVec.y);
    gsModeC[idx] = lamAmpInvK * kVec.x * kVec.y;
}

[numthreads(8, 8, 1)]
void CSMain(uint3 dispatchId : SV_DispatchThreadID, uint groupIndex : SV_GroupIndex) {
    const float L = (tileWorldSize > 1.0) ? tileWorldSize : 128.0;
    const float V = (windSpeed > 0.5) ? windSpeed : 12.0;
    const float lambda = (choppiness > 0.05) ? choppiness : 1.35;

    // Each of the 64 threads initializes 2 Phillips modes into threadgroup shared memory
    InitWaveMode(groupIndex * 2u,      L, V, lambda);
    InitWaveMode(groupIndex * 2u + 1u, L, V, lambda);
    GroupMemoryBarrierWithGroupSync();

    if (any(dispatchId.xy >= SpectrumRes)) return;

    const float2 pos = (float2(dispatchId.xy) / float(SpectrumRes)) * L;

    float h   = 0.0;
    float dhx = 0.0;
    float dhz = 0.0;
    float jxx = 1.0;
    float jzz = 1.0;
    float jxz = 0.0;

    [loop] for (uint i = 0u; i < ModeCount; ++i) {
        const float4 mA = gsModeA[i];
        const float4 mB = gsModeB[i];
        const float  mC = gsModeC[i];
        float s, c;
        sincos(mA.x * pos.x + mA.y * pos.y + mA.w, s, c);
        h   += mA.z * c;
        dhx -= mB.x * s;
        dhz -= mB.y * s;
        jxx -= mB.z * c;
        jzz -= mB.w * c;
        jxz -= mC   * c;
    }

    // 2D Jacobian determinant of horizontal choppy displacement:
    // J < 1 at constructive wave crests (surface compression), J > 1 in troughs
    const float jacobian = jxx * jzz - jxz * jxz;
    const float crestFold = saturate((1.0 - jacobian) * 1.35);

    const uint uavSlot = (spectrumWriteSlot != 0u) ? spectrumWriteSlot : 53u;
    RWTexture2D<float4> outTile = ResourceDescriptorHeap[uavSlot];
    outTile[dispatchId.xy] = float4(h, dhx, dhz, crestFold);
}
