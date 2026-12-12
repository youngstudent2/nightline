#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ww {
std::vector<std::vector<uint8_t>> BuildMipChainRGBA8(
    const uint8_t* rgba, uint32_t w, uint32_t h,
    bool srgb, bool preserveAlphaCoverage, float alphaRef = 0.5f);

enum class GradingLutPreset { Day, Twilight, Night };

// X advances red fastest, matching D3D12 volume copy footprints and trilinear sampling.
inline std::vector<uint8_t> GenerateGradingLut32RGBA8(GradingLutPreset preset) {
    using Color = std::array<float, 3>;
    Color shadow, light;
    switch (preset) {
    case GradingLutPreset::Twilight:
        shadow = {0.008f, -0.046f, 0.096f};
        light = {0.125f, 0.015f, -0.082f};
        break;
    case GradingLutPreset::Night:
        shadow = {-0.105f, -0.028f, 0.125f};
        light = {0.090f, 0.018f, -0.045f};
        break;
    default:
        shadow = {-0.042f, 0.018f, 0.067f};
        light = {0.065f, 0.027f, -0.049f};
        break;
    }
    std::vector<uint8_t> bytes(32 * 32 * 32 * 4);
    for (int b = 0; b < 32; ++b) for (int g = 0; g < 32; ++g) for (int r = 0; r < 32; ++r) {
        const Color rgb{r / 31.0f, g / 31.0f, b / 31.0f};
        const float lum = 0.2126f * rgb[0] + 0.7152f * rgb[1] + 0.0722f * rgb[2];
        const float t = lum * lum * (3.0f - 2.0f * lum);
        const float foliage = preset == GradingLutPreset::Day ?
            0.045f * std::max(0.0f, rgb[1] - std::max(rgb[0], rgb[2])) : 0.0f;
        const size_t index = 4ull * ((b * 32 + g) * 32 + r);
        for (size_t ch = 0; ch < 3; ++ch) {
            const float v = rgb[ch];
            const float tint = std::lerp(shadow[ch], light[ch], t) + (ch == 1 ? foliage : 0.0f);
            bytes[index + ch] = static_cast<uint8_t>(std::lround((v + 4.0f * v * (1.0f - v) * tint) * 255.0f));
        }
        bytes[index + 3] = 255;
    }
    return bytes;
}

uint8_t LinearToSrgbByte(float lin);
std::vector<uint8_t> GenerateLeafAtlasRGBA8(uint32_t size = 1024);
std::vector<uint8_t> GenerateNoiseLutRGBA8(uint32_t size = 256);
std::vector<uint16_t> GenerateCloudMacroR16(uint32_t size = 512);
}
