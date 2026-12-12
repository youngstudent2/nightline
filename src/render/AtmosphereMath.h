#pragma once
#include "../core/Types.h"
#include <cmath>

namespace ww {
inline XMFLOAT4 FroxelDepthParams() {
    constexpr float nearZ = 0.5f, farZ = 480.0f;
    const float scale = 63.f / std::log(farZ / nearZ);
    return {nearZ, farZ, scale, -std::log(nearZ) * scale};
}

inline XMFLOAT4 CloudShadowSnap(XMFLOAT3 eye) {
    constexpr float extent = 3200.f, spacing = 2.f * extent / 512.f;
    return {std::round(eye.x / spacing) * spacing, 500.f,
            std::round(eye.z / spacing) * spacing, extent};
}
}
