#pragma once
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace ww {
struct WorldSample {
    float height;
    float plainsWeight, forestWeight, coastWeight, oceanWeight;
    float meadowFlowerDensity;
};

namespace world_detail {
inline float blend(float a, float b, float t) noexcept { return a + (b - a) * t; }

inline float ramp(float a, float b, float x) noexcept {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
} // namespace world_detail

// Keep in lockstep with the seawalls in Metropolis.h and Common/WorldField.hlsli.
[[nodiscard]] inline float IslandCanalHalfWidth(float) noexcept { return 43.0f; }

[[nodiscard]] inline float SampleIslandHeight(DirectX::XMFLOAT2 xz) noexcept {
    const float coast = 1536.f - std::max(std::abs(xz.x), std::abs(xz.y));
    const float quay = std::max(std::abs(xz.x) - IslandCanalHalfWidth(xz.y), xz.y - 210.f);
    return world_detail::blend(-18.f, 4.5f, world_detail::ramp(-2.f, 2.f, std::min(coast, quay)));
}

[[nodiscard]] inline float SampleTerrainHeight(DirectX::XMFLOAT2 xz) noexcept {
    return SampleIslandHeight(xz);
}

[[nodiscard]] inline WorldSample SampleWorld(DirectX::XMFLOAT2 xz) noexcept {
    const float h = SampleIslandHeight(xz);
    const float ocean = 1.0f - world_detail::ramp(-2.5f, 1.5f, h);
    const float land = 1.0f - ocean;
    return {h, land, 0.0f, ocean * 0.25f, ocean, 0.0f};
}

[[nodiscard]] inline DirectX::XMFLOAT3 SampleTerrainNormal(DirectX::XMFLOAT2 xz, float step = 1.5f) noexcept {
    const float hL = SampleIslandHeight({xz.x - step, xz.y});
    const float hR = SampleIslandHeight({xz.x + step, xz.y});
    const float hD = SampleIslandHeight({xz.x, xz.y - step});
    const float hU = SampleIslandHeight({xz.x, xz.y + step});
    DirectX::XMFLOAT3 n{hL - hR, 2.0f * step, hD - hU};
    DirectX::XMStoreFloat3(&n, DirectX::XMVector3Normalize(DirectX::XMLoadFloat3(&n)));
    return n;
}
} // namespace ww
