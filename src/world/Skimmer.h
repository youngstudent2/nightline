#pragma once
#include "CityWorld.h"

namespace ww {
// H7 single-seat electric racer. Local +Z nose, +Y up. Units in metres.
// Material tags 70 shell, 71 canopy, 72 lights, 73 ion plume.
// Only the plume uses (angle / tau, normalized axial distance) UVs for animation.
[[nodiscard]] WorldMesh BuildSkimmer();
}
