#include "TimeOfDay.h"
#include <algorithm>
#include <cmath>

namespace ww {
namespace {
float WrapHours(float hours) {
    const float wrapped = std::fmod(hours, 24.0f);
    const float positive = wrapped < 0.0f ? wrapped + 24.0f : wrapped;
    return positive < 24.0f ? positive : 0.0f;
}

float Ramp(float a, float b, float value) {
    const float t = std::clamp((value - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

XMFLOAT3 Mix(const XMFLOAT3& a, const XMFLOAT3& b, float t) {
    XMFLOAT3 result;
    XMStoreFloat3(&result, XMVectorLerp(XMLoadFloat3(&a), XMLoadFloat3(&b), t));
    return result;
}

struct Palette {
    float hour;
    XMFLOAT3 zenith;
    XMFLOAT3 horizon;
    XMFLOAT3 sunlight;
};

struct StylePalette {
    float hour;
    XMFLOAT3 shadowTint;
    XMFLOAT4 key;
    XMFLOAT4 fill;
    XMFLOAT4 rim;
};

constexpr StylePalette StylePalettes[] = {
    { 0.0f,  {0.62f, 0.78f, 1.18f}, {0.72f, 0.84f, 1.12f, 0.44f}, {0.68f, 0.82f, 1.16f, 0.88f}, {0.38f, 0.82f, 1.08f, 0.72f}},
    { 4.8f,  {0.62f, 0.78f, 1.18f}, {0.72f, 0.84f, 1.12f, 0.44f}, {0.68f, 0.82f, 1.16f, 0.88f}, {0.38f, 0.82f, 1.08f, 0.72f}},
    { 6.2f,  {0.96f, 0.82f, 1.14f}, {1.02f, 0.92f, 0.94f, 0.48f}, {0.94f, 0.86f, 1.06f, 0.84f}, {1.00f, 0.64f, 0.62f, 0.78f}},
    { 9.0f,  {0.76f, 0.94f, 1.16f}, {1.00f, 0.98f, 0.96f, 0.50f}, {0.92f, 0.98f, 1.08f, 0.78f}, {0.94f, 0.98f, 1.02f, 0.34f}},
    {15.5f,  {0.76f, 0.94f, 1.16f}, {1.00f, 0.98f, 0.96f, 0.50f}, {0.92f, 0.98f, 1.08f, 0.78f}, {0.94f, 0.98f, 1.02f, 0.34f}},
    {18.5f,  {0.96f, 0.76f, 1.14f}, {1.04f, 0.88f, 0.92f, 0.48f}, {0.94f, 0.82f, 1.06f, 0.84f}, {1.00f, 0.54f, 0.68f, 0.82f}},
    {20.5f,  {0.62f, 0.78f, 1.18f}, {0.72f, 0.84f, 1.12f, 0.44f}, {0.68f, 0.82f, 1.16f, 0.88f}, {0.38f, 0.82f, 1.08f, 0.72f}},
    {24.0f,  {0.62f, 0.78f, 1.18f}, {0.72f, 0.84f, 1.12f, 0.44f}, {0.68f, 0.82f, 1.16f, 0.88f}, {0.38f, 0.82f, 1.08f, 0.72f}},
};

XMFLOAT4 Mix4(const XMFLOAT4& a, const XMFLOAT4& b, float t) {
    XMFLOAT4 result;
    XMStoreFloat4(&result, XMVectorLerp(XMLoadFloat4(&a), XMLoadFloat4(&b), t));
    return result;
}

// Anime Wafuu-Cyberpunk Linear RGB sky & sun palettes across 24h cycle.
constexpr Palette Palettes[] = {
    { 0.0f,  {0.004f, 0.008f, 0.028f}, {0.014f, 0.024f, 0.068f}, {0.95f, 0.62f, 0.42f}},
    { 4.5f,  {0.008f, 0.012f, 0.042f}, {0.036f, 0.042f, 0.115f}, {0.98f, 0.60f, 0.40f}},
    { 5.8f,  {0.055f, 0.145f, 0.460f}, {1.100f, 0.440f, 0.360f}, {1.00f, 0.70f, 0.46f}},
    { 7.4f,  {0.038f, 0.235f, 0.720f}, {0.480f, 0.785f, 0.940f}, {1.00f, 0.90f, 0.78f}},
    {10.5f,  {0.024f, 0.225f, 0.760f}, {0.385f, 0.765f, 0.980f}, {1.00f, 0.96f, 0.90f}},
    {14.5f,  {0.024f, 0.215f, 0.740f}, {0.425f, 0.745f, 0.950f}, {1.00f, 0.94f, 0.86f}},
    {16.8f,  {0.052f, 0.152f, 0.495f}, {0.920f, 0.520f, 0.420f}, {1.00f, 0.74f, 0.48f}},
    {18.4f,  {0.045f, 0.040f, 0.245f}, {1.120f, 0.245f, 0.380f}, {1.00f, 0.48f, 0.32f}},
    {19.3f,  {0.022f, 0.024f, 0.145f}, {0.460f, 0.115f, 0.265f}, {1.00f, 0.38f, 0.30f}},
    {21.2f,  {0.005f, 0.009f, 0.032f}, {0.018f, 0.028f, 0.072f}, {0.95f, 0.60f, 0.42f}},
    {24.0f,  {0.004f, 0.008f, 0.028f}, {0.014f, 0.024f, 0.068f}, {0.95f, 0.62f, 0.42f}},
};

XMFLOAT3 Direction(float yaw, float elevation) {
    const float horizontal = std::cos(elevation);
    return {std::sin(yaw) * horizontal, std::sin(elevation), std::cos(yaw) * horizontal};
}
}

TimeOfDay::TimeOfDay(float hours) : hours_(WrapHours(hours)) {}

void TimeOfDay::SetHours(float hours) { hours_ = std::clamp(hours, 0.0f, std::nextafter(24.0f, 0.0f)); }

void TimeOfDay::Update(float dt, float scrub, bool togglePause) {
    if (togglePause) paused_ = !paused_;
    constexpr float hoursPerSecond = 24.0f / 360.0f;
    hours_ = WrapHours(hours_ + dt * ((paused_ ? 0.0f : hoursPerSecond) + scrub * 2.8f));
}

void TimeOfDay::Apply(FrameConstants& frame) const {
    const auto segment = std::upper_bound(std::begin(Palettes), std::end(Palettes), hours_,
                                          [](float hour, const Palette& key) { return hour < key.hour; });
    const auto& from = segment[-1];
    const auto& to = *segment;
    const float t = Ramp(from.hour, to.hour, hours_);
    const float solarOrbit = (hours_ - 12.15f) * (XM_2PI / 24.0f);
    frame.sunDir = Direction(-0.60f * std::sin(solarOrbit), 0.86f * (std::cos(solarOrbit) + 0.142f));
    const float moonOrbit = (hours_ - 0.5f) * (XM_2PI / 24.0f);
    frame.moonDir = Direction(0.30f - 0.73f * std::sin(moonOrbit), 0.43f * std::cos(moonOrbit) - 0.04f);
    const float daylight = Ramp(-0.16f, 0.34f, frame.sunDir.y);
    frame.sunIntensity = Ramp(-0.14f, 0.03f, frame.sunDir.y) * (0.88f + 2.45f * daylight);
    frame.starVisibility = 1.0f - Ramp(-0.29f, -0.09f, frame.sunDir.y);
    frame.moonIntensity = Ramp(-0.08f, 0.15f, frame.moonDir.y) *
                          (0.12f + 0.88f * frame.starVisibility);
    frame.timeOfDay = hours_;
    frame.sunColor = Mix(from.sunlight, to.sunlight, t);
    frame.skyZenithColor = Mix(from.zenith, to.zenith, t);
    frame.skyHorizonColor = Mix(from.horizon, to.horizon, t);
    frame.fogColor = Mix(frame.skyHorizonColor, frame.skyZenithColor, 0.25f);
    frame.fogDensity = 0.00018f + 0.00014f * (1.0f - daylight);
    frame.ambientSkyColor = Mix(frame.skyZenithColor, frame.skyHorizonColor, 0.32f);
    frame.ambientGroundColor = Mix({0.018f, 0.020f, 0.048f}, {0.18f, 0.22f, 0.28f}, daylight);
    frame.cloudCoverage = std::lerp(0.46f, 0.54f, daylight) - 0.10f * frame.starVisibility;
    frame.windEnergy = 0.45f;

    const auto styleSeg = std::upper_bound(std::begin(StylePalettes), std::end(StylePalettes), hours_,
                                           [](float hour, const StylePalette& key) { return hour < key.hour; });
    const auto& sFrom = styleSeg[-1];
    const auto& sTo = *styleSeg;
    const float st = Ramp(sFrom.hour, sTo.hour, hours_);
    const XMFLOAT3 shadowTint = Mix(sFrom.shadowTint, sTo.shadowTint, st);
    frame.paletteShadowTint = {shadowTint.x, shadowTint.y, shadowTint.z, 0.0f};
    frame.paletteKey = Mix4(sFrom.key, sTo.key, st);
    frame.paletteFill = Mix4(sFrom.fill, sTo.fill, st);
    frame.paletteRim = Mix4(sFrom.rim, sTo.rim, st);
    frame.gradeParams = {1.0f, 1.07f, 1.00f, 0.35f};
    frame.gradeLift = {0.965f, 0.995f, 1.06f, 0.35f};
    const float dawn = Ramp(5.3f, 5.85f, hours_) * (1.0f - Ramp(6.4f, 7.1f, hours_));
    const float dusk = Ramp(16.9f, 17.8f, hours_) * (1.0f - Ramp(18.5f, 19.3f, hours_));
    const float twilight = std::max(dawn, dusk), night = frame.starVisibility;
    const float day = std::max(0.0f, 1.0f - twilight - night);
    const float total = day + twilight + night;
    frame.postOpticalD = {day / total, twilight / total, night / total, 0.65f};
    frame.postOpticalA = {1.0f, 0.0f, std::lerp(0.20f, 0.14f, day / total), 0.24f};
    frame.postOpticalB = {0.14f, 0.0f, 1.0f, 5.5f};
    frame.postOpticalC = {0.25f, 0.0f, 800.0f, 220.0f};
    frame.gradeMisc = {0.06f, 0.25f, 0.20f, 0.60f};
}
}
