#pragma once
#include "../core/Settings.h"
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace ww {
struct RenderResolution {
    unsigned width, height;
    bool operator==(const RenderResolution&) const = default;
};

inline RenderResolution ComputeRenderResolution(unsigned displayW, unsigned displayH, UpscaleQuality quality,
                                                float dynamicScale = 1.0f) {
    float scale = 1.0f;
    switch (quality) {
    case UpscaleQuality::Quality: scale = 1.0f / 1.5f; break;
    case UpscaleQuality::Balanced: scale = 1.0f / 1.7f; break;
    case UpscaleQuality::Performance: scale = 0.5f; break;
    case UpscaleQuality::Dynamic: scale = std::clamp(dynamicScale, 0.5f, 1.0f); break;
    case UpscaleQuality::NativeAA: break;
    }
    const unsigned alignment = quality == UpscaleQuality::Dynamic ? 8u : 2u;
    const auto dimension = [&](unsigned display) {
        if (display < 64) return display < alignment ? display : display / alignment * alignment;
        const auto rounded = static_cast<unsigned>(std::round(float(display) * scale / float(alignment))) * alignment;
        // Round the 50% floor upward so an odd display size never drops below half resolution.
        const unsigned minimum = quality == UpscaleQuality::Dynamic
            ? ((display + 2 * alignment - 1) / (2 * alignment)) * alignment : 64u;
        return std::clamp(rounded, std::max(64u, minimum), display / alignment * alignment);
    };
    return {dimension(displayW), dimension(displayH)};
}

inline unsigned ComputeJitterPhaseCount(unsigned renderW, unsigned displayW) {
    const float ratio = float(displayW) / float(std::max(1u, renderW));
    return static_cast<unsigned>(std::clamp(std::ceil(8.0f * ratio * ratio), 8.0f, 64.0f));
}

inline DirectX::XMFLOAT2 ComputeHaltonJitter(unsigned frameIndex, unsigned phaseCount) {
    const auto sample = [&](unsigned base) {
        float value = 0, weight = 1;
        for (unsigned i = frameIndex % std::max(1u, phaseCount) + 1; i; i /= base) {
            weight /= float(base);
            value += weight * float(i % base);
        }
        return value - 0.5f;
    };
    return {sample(2), sample(3)};
}

inline float ComputeMipLodBias(unsigned renderW, unsigned displayW) {
    return renderW < displayW ? std::clamp(-std::log2(float(displayW) / float(std::max(1u, renderW))), -2.0f, 0.0f) : 0.0f;
}

inline float UpdateDynamicScale(float scale, float emaGpuMs, float targetMs) {
    if (emaGpuMs > targetMs * 1.06f) scale -= 1.0f / 32;
    else if (emaGpuMs < targetMs * 0.88f) scale += 1.0f / 64;
    return std::clamp(scale, 0.5f, 1.0f);
}
}
