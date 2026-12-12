#pragma once
#include "../core/Settings.h"
#include "../core/Types.h"

namespace ww {
struct WeatherState {
    float wetness{}, rainIntensity{}, snowIntensity{}, stormDarkness{};
    float cloudCoverage{}, windEnergy{}, oceanWindSpeed{12}, oceanChoppiness{1.35f}, fogMultiplier{1};
    float lightningFlash{}, rainbowIntensity{}, recentRainTimer{};
    XMFLOAT3 lightningPos{};
};

class WeatherSystem {
public:
    void SetImmediate(WeatherMode mode, float sunDirY, bool forceRainbow = false);
    void Update(float dt, WeatherMode requested, XMFLOAT3 cameraPos, float sunDirY, float time,
                XMFLOAT3 cameraForward = {0, 0, 1});
    void Apply(FrameConstants& frame) const;
    const WeatherState& State() const { return state_; }
private:
    WeatherMode targetMode_ = WeatherMode::Clear;
    WeatherState state_{};
    float nextStrike_ = 0.75f, pulseAge_ = 1;
};
}
