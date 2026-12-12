#include "TextureUtil.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ww {
uint8_t LinearToSrgbByte(float lin) {
    const float v = std::clamp(lin, 0.0f, 1.0f);
    const float s = (v <= 0.0031308f) ? (v * 12.92f) : (1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f);
    return static_cast<uint8_t>(std::clamp(std::lround(s * 255.0f), 0L, 255L));
}

namespace {
std::array<float, 256> BuildSrgbToLinearLut() {
    std::array<float, 256> lut{};
    for (uint32_t i = 0; i < 256; ++i) {
        const float s = static_cast<float>(i) / 255.0f;
        lut[i] = (s <= 0.04045f) ? (s / 12.92f) : std::pow((s + 0.055f) / 1.055f, 2.4f);
    }
    return lut;
}

float AlphaCoverage(const uint8_t* rgba, uint32_t w, uint32_t h, float alphaRef) {
    const size_t total = size_t{w} * h;
    if (total == 0) return 0.0f;
    const float threshold = alphaRef * 255.0f;
    size_t pass = 0;
    for (size_t i = 0; i < total; ++i) {
        if (static_cast<float>(rgba[i * 4 + 3]) >= threshold) ++pass;
    }
    return static_cast<float>(pass) / static_cast<float>(total);
}

// Match the lattice hash and cubic interpolation in Common/Noise.hlsli.
float CloudLatticeValue(int x, int y, int z) {
    uint32_t h = static_cast<uint32_t>(x) + static_cast<uint32_t>(y) * 0x9e3779b9u +
                 static_cast<uint32_t>(z) * 0x85ebca6bu;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return static_cast<float>((h ^ (h >> 16)) >> 8) / 16777216.0f;
}

float CubicWeight(float t) { return t * t * (3.0f - 2.0f * t); }

template<int Period>
struct CloudNoiseSlice {
    std::array<float, Period * Period> lattice;
    float phaseX, phaseY;

    CloudNoiseSlice(float x, float y, float z) {
        // Retain the legacy cells around the starting valley. This periodic window
        // also preserves the coverage distribution without clamping either tail.
        const int firstX = static_cast<int>(std::floor(x)) - Period / 3;
        const int firstY = static_cast<int>(std::floor(y)) - Period / 5;
        const int iz = static_cast<int>(std::floor(z));
        phaseX = x - static_cast<float>(firstX);
        phaseY = y - static_cast<float>(firstY);
        const float fz = CubicWeight(z - static_cast<float>(iz));
        for (int j = 0; j < Period; ++j) {
            for (int i = 0; i < Period; ++i) {
                lattice[j * Period + i] = std::lerp(CloudLatticeValue(firstX + i, firstY + j, iz),
                                                    CloudLatticeValue(firstX + i, firstY + j, iz + 1), fz);
            }
        }
    }

    float Sample(float u, float v) const {
        const float x = u * Period + phaseX, y = v * Period + phaseY;
        const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
        const float fx = CubicWeight(x - static_cast<float>(ix)), fy = CubicWeight(y - static_cast<float>(iy));
        const auto wrap = [](int i) { return (i % Period + Period) % Period; };
        const int x0 = wrap(ix), x1 = wrap(ix + 1);
        const int row0 = wrap(iy) * Period, row1 = wrap(iy + 1) * Period;
        return std::lerp(std::lerp(lattice[row0 + x0], lattice[row0 + x1], fx),
                         std::lerp(lattice[row1 + x0], lattice[row1 + x1], fx), fy);
    }
};
// A shuffled, evenly spaced lattice has an exact centered mean and includes both UNORM endpoints.
template<int Period>
struct PeriodicLattice {
    std::array<float, Period * Period> values;
    explicit PeriodicLattice(uint32_t seed) {
        for (size_t i = 0; i < values.size(); ++i) values[i] = float(i) / float(values.size() - 1);
        for (uint32_t i = Period * Period - 1; i > 0; --i) {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            std::swap(values[i], values[seed % (i + 1)]);
        }
    }
    struct Sample { float value, dx, dy; };
    Sample Evaluate(float u, float v) const {
        const float x = u * Period, y = v * Period;
        const int ix = static_cast<int>(x), iy = static_cast<int>(y);
        const float tx = x - float(ix), ty = y - float(iy);
        const float fx = CubicWeight(tx), fy = CubicWeight(ty);
        const auto at = [&](int i, int j) { return values[(j % Period) * Period + i % Period]; };
        const float a = at(ix, iy), b = at(ix + 1, iy), c = at(ix, iy + 1), d = at(ix + 1, iy + 1);
        return {std::lerp(std::lerp(a, b, fx), std::lerp(c, d, fx), fy),
                6.0f * tx * (1.0f - tx) * std::lerp(b - a, d - c, fy),
                6.0f * ty * (1.0f - ty) * std::lerp(c - a, d - b, fx)};
    }
};
} // namespace

std::vector<uint8_t> GenerateNoiseLutRGBA8(uint32_t size) {
    const PeriodicLattice<16> base(223u);
    const PeriodicLattice<32> mid(853u);
    const PeriodicLattice<64> fine(1571u);
    std::vector<uint8_t> data(size_t{size} * size * 4);
    const auto encode = [](float v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    for (uint32_t y = 0; y < size; ++y) {
        for (uint32_t x = 0; x < size; ++x) {
            // Put the base knots on texel centers. Linear wrap joins the last segment to the first knot.
            const float u = float(x) / float(size), v = float(y) / float(size);
            const auto a = base.Evaluate(u, v);
            const auto b = mid.Evaluate(u, v);
            const auto c = fine.Evaluate(u, v);
            auto* pixel = data.data() + (size_t{y} * size + x) * 4;
            pixel[0] = encode(a.value);
            pixel[1] = encode((4 * a.value + 2 * b.value + c.value) / 7);
            pixel[2] = encode(0.5f + (a.dx + b.dx) / 6);
            pixel[3] = encode(0.5f + (a.dy + b.dy) / 6);
        }
    }
    return data;
}

std::vector<uint16_t> GenerateCloudMacroR16(uint32_t size) {
    std::vector<uint16_t> data(size_t{size} * size);
    const CloudNoiseSlice<7> warpX(3.7f, -9.1f, 1.4f), warpY(-11.3f, 6.2f, 4.9f);
    const CloudNoiseSlice<10> primary(1.9f, -4.3f, 0.8f);
    const CloudNoiseSlice<22> secondary(-7.4f, 2.8f, 2.3f);
    for (uint32_t y = 0; y < size; ++y) {
        for (uint32_t x = 0; x < size; ++x) {
            // The wrap sampler interpolates across the boundary between texel centers.
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
            const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
            const float wu = u + (warpX.Sample(u, v) - 0.5f) * (0.85f / 10.0f);
            const float wv = v + (warpY.Sample(u, v) - 0.5f) * (0.85f / 10.0f);
            const float macro = primary.Sample(wu, wv) * 0.65f + secondary.Sample(wu, wv) * 0.35f;
            data[size_t{y} * size + x] = static_cast<uint16_t>(std::lround(macro * 65535.0f));
        }
    }
    return data;
}

std::vector<std::vector<uint8_t>> BuildMipChainRGBA8(
    const uint8_t* rgba, uint32_t w, uint32_t h,
    bool srgb, bool preserveAlphaCoverage, float alphaRef) {
    std::vector<std::vector<uint8_t>> mips;
    if (!rgba || w == 0 || h == 0) return mips;

    static const auto srgbLut = BuildSrgbToLinearLut();
    const size_t baseBytes = size_t{w} * h * 4;
    mips.emplace_back(rgba, rgba + baseBytes);

    const float targetCoverage = preserveAlphaCoverage ? AlphaCoverage(rgba, w, h, alphaRef) : 0.0f;

    uint32_t prevW = w, prevH = h;
    while (prevW > 1 || prevH > 1) {
        const uint32_t curW = std::max(1u, prevW / 2);
        const uint32_t curH = std::max(1u, prevH / 2);
        const auto& src = mips.back();
        std::vector<uint8_t> dst(size_t{curW} * curH * 4);
        std::vector<float> rawAlpha(preserveAlphaCoverage ? size_t{curW} * curH : 0);

        for (uint32_t y = 0; y < curH; ++y) {
            const uint32_t sy0 = std::min(prevH - 1, y * 2);
            const uint32_t sy1 = std::min(prevH - 1, y * 2 + 1);
            for (uint32_t x = 0; x < curW; ++x) {
                const uint32_t sx0 = std::min(prevW - 1, x * 2);
                const uint32_t sx1 = std::min(prevW - 1, x * 2 + 1);
                const size_t idx[4] = {
                    (size_t{sy0} * prevW + sx0) * 4,
                    (size_t{sy0} * prevW + sx1) * 4,
                    (size_t{sy1} * prevW + sx0) * 4,
                    (size_t{sy1} * prevW + sx1) * 4
                };

                float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    const uint8_t* p = &src[idx[k]];
                    if (srgb) {
                        r += srgbLut[p[0]];
                        g += srgbLut[p[1]];
                        b += srgbLut[p[2]];
                    } else {
                        r += static_cast<float>(p[0]) / 255.0f;
                        g += static_cast<float>(p[1]) / 255.0f;
                        b += static_cast<float>(p[2]) / 255.0f;
                    }
                    a += static_cast<float>(p[3]) / 255.0f;
                }
                r *= 0.25f;
                g *= 0.25f;
                b *= 0.25f;
                a *= 0.25f;

                const size_t outIdx = (size_t{y} * curW + x) * 4;
                if (srgb) {
                    dst[outIdx + 0] = LinearToSrgbByte(r);
                    dst[outIdx + 1] = LinearToSrgbByte(g);
                    dst[outIdx + 2] = LinearToSrgbByte(b);
                } else {
                    dst[outIdx + 0] = static_cast<uint8_t>(std::clamp(std::lround(r * 255.0f), 0L, 255L));
                    dst[outIdx + 1] = static_cast<uint8_t>(std::clamp(std::lround(g * 255.0f), 0L, 255L));
                    dst[outIdx + 2] = static_cast<uint8_t>(std::clamp(std::lround(b * 255.0f), 0L, 255L));
                }
                dst[outIdx + 3] = static_cast<uint8_t>(std::clamp(std::lround(a * 255.0f), 0L, 255L));
                if (preserveAlphaCoverage) rawAlpha[size_t{y} * curW + x] = a;
            }
        }

        if (preserveAlphaCoverage && targetCoverage > 0.0f) {
            float lo = 0.25f, hi = 4.0f;
            const size_t count = size_t{curW} * curH;
            for (int iter = 0; iter < 14; ++iter) {
                const float mid = 0.5f * (lo + hi);
                size_t pass = 0;
                for (size_t i = 0; i < count; ++i) {
                    if (std::min(1.0f, rawAlpha[i] * mid) >= alphaRef) ++pass;
                }
                const float cov = static_cast<float>(pass) / static_cast<float>(count);
                if (cov < targetCoverage) lo = mid;
                else hi = mid;
            }
            const float scale = 0.5f * (lo + hi);
            for (size_t i = 0; i < count; ++i) {
                dst[i * 4 + 3] = static_cast<uint8_t>(
                    std::clamp(std::lround(std::min(1.0f, rawAlpha[i] * scale) * 255.0f), 0L, 255L));
            }
        }

        mips.push_back(std::move(dst));
        prevW = curW;
        prevH = curH;
    }
    return mips;
}

std::vector<uint8_t> GenerateLeafAtlasRGBA8(uint32_t size) {
    std::vector<uint8_t> data(size_t{size} * size * 4, 0);
    if (size == 0) return data;

    const uint32_t cellSize = size / 2;
    auto hashFloat = [](uint32_t s) -> float {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<float>(s & 0xFFFFFFu) / static_cast<float>(0x1000000u);
    };

    struct Leaf {
        float ox, oy;
        float ca, sa;
        float len, width;
        float shadeBias;
    };

    constexpr float Pi = 3.14159265359f;
    for (uint32_t cy = 0; cy < 2; ++cy) {
        for (uint32_t cx = 0; cx < 2; ++cx) {
            const uint32_t cellId = cy * 2 + cx;
            uint32_t seed = 0x9E3779B9u ^ (cellId * 0x85EBCA6Bu + 17u);
            auto nextRand = [&]() {
                seed = seed * 1664525u + 1013904223u;
                return hashFloat(seed);
            };

            // Painterly Studio Ghibli foliage sprig: 14 lush overlapping rounded leaves clustered organically around center.
            const uint32_t leafCount = 14u;
            std::vector<Leaf> leaves;
            leaves.reserve(leafCount);
            const float centerX = 0.50f + (nextRand() - 0.5f) * 0.03f;
            const float centerY = 0.54f + (nextRand() - 0.5f) * 0.03f;

            for (uint32_t k = 0; k < leafCount; ++k) {
                const bool outerRing = k < 10u;
                const float ringFrac = outerRing
                    ? static_cast<float>(k) / 10.0f
                    : static_cast<float>(k - 10u) / 4.0f;
                const float ang = ringFrac * (2.0f * Pi) + (outerRing ? 0.0f : 0.42f) + (nextRand() - 0.5f) * 0.34f;
                const float radialOff = outerRing ? (0.05f + nextRand() * 0.06f) : (0.01f + nextRand() * 0.03f);
                const float len = outerRing ? (0.29f + nextRand() * 0.10f) : (0.24f + nextRand() * 0.07f);
                const float width = len * (0.44f + nextRand() * 0.14f);
                leaves.push_back({
                    centerX + std::sin(ang) * radialOff,
                    centerY - std::cos(ang) * radialOff,
                    std::cos(ang),
                    std::sin(ang),
                    len,
                    width,
                    (outerRing ? 0.02f : 0.08f) + (nextRand() - 0.5f) * 0.08f
                });
            }

            const float invCell = 1.0f / static_cast<float>(cellSize);
            for (uint32_t py = 0; py < cellSize; ++py) {
                const float v = (static_cast<float>(py) + 0.5f) * invCell;
                for (uint32_t px = 0; px < cellSize; ++px) {
                    const float u = (static_cast<float>(px) + 0.5f) * invCell;

                    float bestCov = 0.0f;
                    float bestLum = 0.86f;

                    for (const auto& leaf : leaves) {
                        const float dx = u - leaf.ox;
                        const float dy = leaf.oy - v;
                        // Local leaf coordinates: ly along leaf axis (outward), lx perpendicular
                        const float ly = dx * leaf.sa + dy * leaf.ca;
                        const float lx = dx * leaf.ca - dy * leaf.sa;
                        if (ly < -0.02f || ly > leaf.len + 0.02f) continue;

                        const float t = std::clamp(ly / leaf.len, 0.0f, 1.0f);
                        const float halfW = leaf.width * std::pow(std::sin(Pi * t), 0.62f);
                        const float distPx = (std::abs(lx) - halfW) * static_cast<float>(cellSize);
                        const float endDistPx = std::max(-ly, ly - leaf.len) * static_cast<float>(cellSize);
                        const float signedPx = std::max(distPx, endDistPx);
                        const float cov = std::clamp(0.5f - signedPx, 0.0f, 1.0f);
                        if (cov > bestCov) {
                            bestCov = cov;
                            const float across = (halfW > 1e-4f) ? std::clamp(lx / halfW, -1.0f, 1.0f) : 0.0f;
                            const float rib = std::exp(-std::abs(lx) * static_cast<float>(cellSize) * 0.35f) * (1.0f - t * 0.65f);
                            float lum = 0.80f + 0.16f * (0.5f + 0.5f * across) + 0.16f * t + leaf.shadeBias;
                            lum = std::lerp(lum, 0.70f, rib * 0.45f);
                            bestLum = std::clamp(lum, 0.58f, 1.0f);
                        }
                    }

                    const uint32_t gx = cx * cellSize + px;
                    const uint32_t gy = cy * cellSize + py;
                    const size_t idx = (size_t{gy} * size + gx) * 4;
                    const uint8_t g = static_cast<uint8_t>(std::clamp(std::lround(bestLum * 255.0f), 0L, 255L));
                    data[idx + 0] = g;
                    data[idx + 1] = g;
                    data[idx + 2] = g;
                    data[idx + 3] = static_cast<uint8_t>(std::clamp(std::lround(bestCov * 255.0f), 0L, 255L));
                }
            }
        }
    }
    return data;
}
}
