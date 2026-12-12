#pragma once
#include "../core/Types.h"

namespace ww {
struct FlightState {
    XMFLOAT3 position{}, velocity{}, forward{};
    XMFLOAT3 acceleration{}, windVelocity{}, impactNormal{0, 1, 0};
    float speed = 68.0f, yaw = 0.30f, pitch = 0.0f, bank = 0.0f;
    float roll = 0.0f, rollRate = 0.0f, turn = 0.0f, drift = 0.0f;
    float driftSlip = 0.0f;      // Visual/aerodynamic yaw slip angle (rad) during high-speed drift
    float laneShift = 0.0f;      // -1..+1 active lateral barrel-roll lane-change impulse envelope
    float altitudeAGL = 16.0f, skimFactor = 0.0f;
    float windEnergy = 0.32f;    // Normalized energy reserve
    float throttle = 0.0f;       // Smoothed analog RT engine power demand (0..1)
    float boost = 0.0f, surge = 0.0f, flap = 0.0f;
    float impactRecoil = 0.0f, gLoad = 1.0f;
    bool hovering = false;
};
}
