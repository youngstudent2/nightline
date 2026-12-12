#include "../Common/SharedCB.hlsli"

cbuffer TaaPass : register(b1) {
    uint srvHistoryPrev;
    uint uavHistoryCur;
};

SamplerState linearClamp : register(s0);

float3 RGBToYCoCg(float3 rgb) {
    const float y  =  0.25 * rgb.r + 0.5 * rgb.g + 0.25 * rgb.b;
    const float co =  0.5  * rgb.r               - 0.5  * rgb.b;
    const float cg = -0.25 * rgb.r + 0.5 * rgb.g - 0.25 * rgb.b;
    return float3(y, co, cg);
}

float3 YCoCgToRGB(float3 ycocg) {
    const float tmp = ycocg.x - ycocg.z;
    return float3(tmp + ycocg.y, ycocg.x + ycocg.z, tmp - ycocg.y);
}

float3 SampleHistoryCatmullRom(Texture2D<float4> tex, float2 uv, float2 texSize, float2 invTexSize) {
    const float2 pos = uv * texSize - 0.5;
    const float2 center = floor(pos) + 0.5;
    const float2 f = pos - floor(pos);
    const float2 f2 = f * f;
    const float2 f3 = f2 * f;

    const float2 w0 = f2 - 0.5 * (f3 + f);
    const float2 w1 = 1.5 * f3 - 2.5 * f2 + 1.0;
    const float2 w3 = 0.5 * (f3 - f2);
    const float2 w2 = 1.0 - w0 - w1 - w3;

    const float2 w12 = w1 + w2;
    const float2 tc0 = (center - 1.0) * invTexSize;
    const float2 tc3 = (center + 2.0) * invTexSize;
    const float2 tc12 = (center + w2 / max(w12, 1e-5)) * invTexSize;

    const float3 s10 = tex.SampleLevel(linearClamp, float2(tc12.x, tc0.y), 0).rgb;
    const float3 s01 = tex.SampleLevel(linearClamp, float2(tc0.x, tc12.y), 0).rgb;
    const float3 s11 = tex.SampleLevel(linearClamp, float2(tc12.x, tc12.y), 0).rgb;
    const float3 s21 = tex.SampleLevel(linearClamp, float2(tc3.x, tc12.y), 0).rgb;
    const float3 s12 = tex.SampleLevel(linearClamp, float2(tc12.x, tc3.y), 0).rgb;

    const float cw0 = w12.x * w0.y;
    const float cw1 = w0.x  * w12.y;
    const float cw2 = w12.x * w12.y;
    const float cw3 = w3.x  * w12.y;
    const float cw4 = w12.x * w3.y;
    const float wSum = max(1e-5, cw0 + cw1 + cw2 + cw3 + cw4);
    return max(0.0, (s10 * cw0 + s01 * cw1 + s11 * cw2 + s21 * cw3 + s12 * cw4) / wSum);
}

// Separable three-texel Blackman-Harris reconstruction window.
float2 Window(float2 distance) {
    float2 angle = min(abs(distance) / 1.5, 1.0) * 3.14159265;
    return 0.35875 + 0.48829 * cos(angle) + 0.14128 * cos(2*angle) + 0.01168 * cos(3*angle);
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(displayMetrics.xy))) return;
    Texture2D<float4> color = ResourceDescriptorHeap[18];
    Texture2D<float> depth = ResourceDescriptorHeap[19];
    Texture2D<float2> velocity = ResourceDescriptorHeap[60];
    Texture2D<float> reactiveMask = ResourceDescriptorHeap[122];
    Texture2D<float> witchMask = ResourceDescriptorHeap[124];
    Texture2D<float4> history = ResourceDescriptorHeap[srvHistoryPrev];
    RWTexture2D<float4> output = ResourceDescriptorHeap[uavHistoryCur];
    float2 uv = (id.xy + 0.5) * displayMetrics.zw;
    if (taaParams.z < 0.5) {
        output[id.xy] = float4(max(0, color.SampleLevel(linearClamp, RenderTextureUv(uv, 1), 0).rgb), 1);
        return;
    }

    int2 center = RenderPixel(uv), nearest = center;
    float closest = depth.Load(int3(center, 0));
    float2 srcPos = uv * screenSize + jitterParams.xy;
    float3 sum = 0, m1 = 0, m2 = 0;
    float kernelSum = 0, karisSum = 0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            int2 tap = center + int2(x,y);
            int3 address = int3(clamp(tap, 0, int2(screenSize)-1), 0);
            float z = depth.Load(address);
            if (z > closest) { closest = z; nearest = address.xy; }
            float3 yc = RGBToYCoCg(max(0, color.Load(address).rgb));
            float karis = rcp(1 + yc.x);
            m1 += yc * karis;
            m2 += yc * yc * karis;
            karisSum += karis;
            float2 w = Window(tap + 0.5 - srcPos);
            sum += yc * (w.x * w.y);
            kernelSum += w.x * w.y;
        }
    }
    float3 current = sum / max(kernelSum, 1e-6);
    float2 motion = velocity.Load(int3(nearest, 0));
    float2 prevUv = uv + motion;
    if (all(prevUv >= 0) && all(prevUv <= 1)) {
        // A translucent effect can cover the center without covering the dilated foreground sample.
        float reactive = max(reactiveMask.Load(int3(nearest, 0)), reactiveMask.Load(int3(center, 0)));
        float3 mean = m1 / karisSum;
        float3 extent = lerp(1.15, 0.75, reactive) * sqrt(max(0, m2 / karisSum - mean*mean));
        float3 prev = RGBToYCoCg(SampleHistoryCatmullRom(history, prevUv, displayMetrics.xy, displayMetrics.zw));
        prev = clamp(prev, mean - extent, mean + extent);
        float ratio = displayMetrics.x / screenSize.x;
        float alpha = clamp(0.08 / (ratio * ratio), 0.04, 0.12)
                    + 0.12 * saturate(length(motion * displayMetrics.xy) / 8);
        if (witchMask.Load(int3(nearest, 0)) > 0.5) alpha = max(alpha, 0.18);
        alpha = lerp(alpha, 0.80, reactive);
        float a = alpha / (1 + current.x), b = (1 - alpha) / (1 + max(0, prev.x));
        current = (a * current + b * prev) / (a + b);
    }
    output[id.xy] = float4(max(0, YCoCgToRGB(current)), 1);
}
