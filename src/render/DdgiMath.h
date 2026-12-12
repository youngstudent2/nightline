#pragma once
#include "../core/Types.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace ww {
inline constexpr std::array<float, 3> DdgiSpacings{4, 14, 42};

// Signed octahedral coordinates in [-1, 1]. Zero belongs to the positive fold.
inline XMFLOAT2 OctEncode(XMFLOAT3 n) noexcept {
    const float length = std::max(1e-10f, std::abs(n.x) + std::abs(n.y) + std::abs(n.z));
    const float x = n.x / length, y = n.y / length;
    if (n.z >= 0) return {x, y};
    return {(1 - std::abs(y)) * (x < 0 ? -1.f : 1.f), (1 - std::abs(x)) * (y < 0 ? -1.f : 1.f)};
}

inline XMFLOAT3 OctDecode(XMFLOAT2 uv) noexcept {
    const float z = 1 - std::abs(uv.x) - std::abs(uv.y);
    const float fold = std::max(-z, 0.f);
    XMFLOAT3 n{uv.x + (uv.x < 0 ? fold : -fold), uv.y + (uv.y < 0 ? fold : -fold), z};
    XMStoreFloat3(&n, XMVector3Normalize(XMLoadFloat3(&n)));
    return n;
}

struct DdgiCascade {
    XMINT3 originCell{}, scrollDelta{};
    XMFLOAT3 worldOrigin{};
    bool needsFullReset = false;
};

inline DdgiCascade UpdateDdgiCascade(XMINT3 previous, XMFLOAT3 camera, float spacing, bool forceReset) noexcept {
    const auto cell = [spacing](float v) { return static_cast<int>(std::floor(v / spacing)); };
    XMINT3 origin{cell(camera.x) - 8, std::max(cell(camera.y) - 3, cell(-48)), cell(camera.z) - 8};
    XMINT3 d{origin.x - previous.x, origin.y - previous.y, origin.z - previous.z};
    return {origin, d, {origin.x * spacing, origin.y * spacing, origin.z * spacing},
            forceReset || std::max({std::abs(d.x), std::abs(d.y), std::abs(d.z)}) >= 4};
}

// The schedule retains the last published origin for each idle cascade so the
// shading pass cannot expose newly wrapped slices until they have been traced.
struct DdgiSchedule {
    std::array<XMINT3, 3> cells{};
    unsigned warmupFrames = 0;
    bool valid = false;
};
struct DdgiUpdate {
    std::array<DdgiCascade, 3> cascades{};
    unsigned mask = 0;
    bool hasBounceHistory = false;
    bool replaceAll = false;
};
inline DdgiUpdate ScheduleDdgi(DdgiSchedule& state, XMFLOAT3 camera, unsigned frame,
                               bool enabled, bool historyValid) noexcept {
    DdgiUpdate update;
    if (!enabled) {
        state.valid = false;
        return update;
    }
    bool reset = !state.valid || !historyValid;
    for (unsigned i = 0; i < 3; ++i) {
        update.cascades[i] = UpdateDdgiCascade(state.cells[i], camera, DdgiSpacings[i], reset);
        reset |= update.cascades[i].needsFullReset;
    }
    if (reset) state.warmupFrames = 3;
    constexpr unsigned roundRobin[]{0,1,0,2};
    update.replaceAll = state.warmupFrames > 0;
    update.mask = update.replaceAll ? 7u : 1u << roundRobin[frame % 4];
    update.hasBounceHistory = !reset;
    for (unsigned i = 0; i < 3; ++i)
        if (update.mask & (1u << i)) state.cells[i] = update.cascades[i].originCell;
    state.valid = true;
    if (state.warmupFrames) --state.warmupFrames;
    return update;
}
}
