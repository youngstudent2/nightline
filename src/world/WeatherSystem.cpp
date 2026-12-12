#include "WeatherSystem.h"
#include <algorithm>
#include <cmath>

namespace ww {
namespace {
WeatherState Climate(WeatherMode mode) {
    // Weather changes cloud cover and wind over the sea, never the drive charge.
    switch (mode) {
    case WeatherMode::Cloudy:     return {0, 0, 0, .16f, .20f, .05f, 13, 1.4f, 1.15f};
    case WeatherMode::Rain:       return {.82f, .73f, 0, .45f, .33f, .22f, 15, 1.55f, 1.65f};
    case WeatherMode::Storm:      return {1, 1, 0, .90f, .46f, .55f, 21, 1.85f, 2.2f};
    case WeatherMode::AlpineSnow: return {.24f, 0, .90f, .22f, .25f, .08f, 11, 1.25f, 1.55f};
    default: return {};
    }
}
bool Rainy(WeatherMode mode) { return mode == WeatherMode::Rain || mode == WeatherMode::Storm; }
}

void WeatherSystem::SetImmediate(WeatherMode mode, float sunDirY, bool forceRainbow) {
    targetMode_ = mode;
    state_ = Climate(mode);
    if (forceRainbow && sunDirY > .05f) {
        state_.recentRainTimer = 45;
        state_.rainbowIntensity = .85f;
    }
    nextStrike_ = .75f;
    pulseAge_ = 1;
}

void WeatherSystem::Update(float dt, WeatherMode requested, XMFLOAT3 cameraPos, float sunDirY, float time,
                           XMFLOAT3 forward) {
    dt = std::max(dt, 0.f);
    if (Rainy(targetMode_) && requested == WeatherMode::Clear && sunDirY > .05f)
        state_.recentRainTimer = 45;
    targetMode_ = requested;
    auto goal = Climate(requested);
    // All navigable rooftops are below the port's snow line.
    // Snow remains available as a separate weather preset.
    const float blend = -std::expm1(-dt * .54f);
    for (auto member : {&WeatherState::wetness, &WeatherState::rainIntensity, &WeatherState::snowIntensity,
                        &WeatherState::stormDarkness, &WeatherState::cloudCoverage, &WeatherState::windEnergy,
                        &WeatherState::oceanWindSpeed, &WeatherState::oceanChoppiness, &WeatherState::fogMultiplier})
        state_.*member = std::lerp(state_.*member, goal.*member, blend);

    state_.recentRainTimer = std::max(0.f, state_.recentRainTimer - dt);
    const float bow = requested == WeatherMode::Clear && sunDirY > .05f
        ? .85f * std::min(1.f, state_.recentRainTimer / 5.f) : 0.f;
    state_.rainbowIntensity = std::lerp(state_.rainbowIntensity, bow, blend);
    state_.lightningFlash = 0;
    if (requested != WeatherMode::Storm) {
        nextStrike_ = .75f;
        pulseAge_ = 1;
        return;
    }
    nextStrike_ -= dt;
    pulseAge_ += dt;
    if (nextStrike_ <= 0) {
        const float heading = std::atan2(forward.x, forward.z) + .42f * std::sin(time * 1.79f);
        const float rise = std::clamp(605.f - cameraPos.y, 240.f, 625.f);
        const float range = std::min(520.f + 155.f * std::cos(time * 2.1f), std::sqrt(900.f*900.f - rise*rise));
        state_.lightningPos = {cameraPos.x + range * std::sin(heading), cameraPos.y + rise,
                               cameraPos.z + range * std::cos(heading)};
        nextStrike_ = 7.5f + 2.7f * std::sin(time * 1.38f);
        pulseAge_ = 0;
    }
    const float second = pulseAge_ - .17f;
    state_.lightningFlash = std::max(std::exp(-pulseAge_ * 31.f),
                                    second >= 0 ? .94f * std::exp(-second * 17.f) : 0.f);
}

void WeatherSystem::Apply(FrameConstants& frame) const {
    const auto& s = state_;
    frame.cloudCoverage = std::min(1.f, frame.cloudCoverage + s.cloudCoverage);
    frame.fogDensity *= s.fogMultiplier;
    frame.ambientSkyColor.x *= 1.f - .26f*s.stormDarkness;
    frame.ambientSkyColor.y *= 1.f - .19f*s.stormDarkness;
    frame.ambientSkyColor.z *= 1.f - .08f*s.stormDarkness;
    frame.sunIntensity *= 1.f - .58f * s.stormDarkness;
    frame.weatherParamsA = {s.wetness, s.rainIntensity, s.snowIntensity, s.stormDarkness};
    frame.weatherParamsB = {s.lightningFlash, s.rainbowIntensity, s.oceanWindSpeed, s.oceanChoppiness};
    frame.weatherLightningPos = {s.lightningPos.x, s.lightningPos.y, s.lightningPos.z, s.fogMultiplier};
}
}
