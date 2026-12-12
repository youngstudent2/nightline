#pragma once
#include "../core/Types.h"
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace ww {
enum class CyberLightKind : std::uint32_t {
    Point = 0,
    Spot = 1,
    RectArea = 2,
    Tube = 3
};

struct SceneLight {
    XMFLOAT3 position;  float radius;
    XMFLOAT3 color;     float intensity;
    XMFLOAT3 direction; float sizeParam; // Spot: unit dir & cosOuter; Rect: normal & halfExtent; Tube: halfAxis & tubeRadius
    XMFLOAT4 params;    // x=nightWeight, y=flickerAmp, z=phase, w=kind (0..3)
};
static_assert(sizeof(SceneLight) == 64);
inline constexpr std::uint32_t MaxSceneLights = 1024u;
inline constexpr unsigned ClusterWidth = 16, ClusterHeight = 9, ClusterDepth = 24, ClusterLightLimit = 32;

inline XMFLOAT4 ClusterDepthParams() noexcept {
    constexpr float nearZ = 0.35f, farZ = 1200.f;
    const float scale = ClusterDepth / std::log(farZ / nearZ);
    return {nearZ, farZ, scale, -std::log(nearZ) * scale};
}
inline unsigned ClusterDepthSlice(float z) noexcept {
    const auto p = ClusterDepthParams();
    return static_cast<unsigned>(std::clamp(std::log(std::max(p.x, z)) * p.z + p.w, 0.f, float(ClusterDepth - 1)));
}

inline std::vector<SceneLight> SelectActiveSceneLights(std::span<const SceneLight> allLights, XMFLOAT3 focusPos) {
    std::vector<SceneLight> lights(allLights.begin(), allLights.end());
    if (lights.size() > MaxSceneLights) {
        const auto distanceSq = [&](const SceneLight& l) {
            const float dx = l.position.x - focusPos.x;
            const float dy = l.position.y - focusPos.y;
            const float dz = l.position.z - focusPos.z;
            return dx * dx + dy * dy + dz * dz;
        };
        std::nth_element(lights.begin(), lights.begin() + MaxSceneLights, lights.end(),
                         [&](const auto& a, const auto& b) { return distanceSq(a) < distanceSq(b); });
        lights.resize(MaxSceneLights);
    }
    return lights;
}
}
