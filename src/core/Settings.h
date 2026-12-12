#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <optional>
#include <vector>

namespace ww {
enum class HdrMode { Auto, ForceOn, ForceOff };
enum class WeatherMode { Clear, Cloudy, Rain, Storm, AlpineSnow };
inline constexpr std::string_view WeatherNames[] = {"clear", "cloudy", "rain", "storm", "snow"};

constexpr std::optional<WeatherMode> ParseWeatherMode(std::string_view value) {
    for (int i = 0; i < 5; ++i)
        if (value == WeatherNames[i]) return static_cast<WeatherMode>(i);
    return {};
}
constexpr WeatherMode CycleWeather(WeatherMode mode, int direction = 1) {
    return static_cast<WeatherMode>((static_cast<int>(mode) + direction + 5) % 5);
}
enum class DofMode { Off, AutoHover, AlwaysOn };

enum class UpscalerMode { Off, Taau, Fsr3, Dlss };
enum class UpscaleQuality { NativeAA, Quality, Balanced, Performance, Dynamic };
enum class ReflexMode { Off, On, OnPlusBoost };

struct RenderCapabilities {
    bool dlssSupported = false, dlssFgSupported = false, dlssFgActive = false;
    bool fsr3Supported = false, reflexSupported = false, vrsTier2Supported = false;
};

constexpr UpscalerMode ResolveUpscaler(UpscalerMode requested, const RenderCapabilities& caps) {
    if (requested == UpscalerMode::Dlss && !caps.dlssSupported) requested = UpscalerMode::Fsr3;
    if (requested == UpscalerMode::Fsr3 && !caps.fsr3Supported) requested = UpscalerMode::Taau;
    return requested;
}

constexpr ReflexMode EffectiveReflex(ReflexMode requested, bool fgActive) {
    return fgActive && requested == ReflexMode::Off ? ReflexMode::On : requested;
}

constexpr std::optional<ReflexMode> ParseReflexMode(std::wstring_view value) {
    if (value == L"off") return ReflexMode::Off;
    if (value == L"on") return ReflexMode::On;
    if (value == L"boost") return ReflexMode::OnPlusBoost;
    return {};
}

struct GameSettings {
    UpscalerMode upscaler = UpscalerMode::Taau;
    UpscaleQuality upscaleQuality = UpscaleQuality::NativeAA;
    ReflexMode reflexMode = ReflexMode::On;
    bool dlssFrameGen = false, vrsEnabled = false;
    float motionBlurStrength = 0.0f;
    void SetUpscaler(UpscalerMode mode) {
        upscaler = mode;
        taaEnabled = mode != UpscalerMode::Off;
    }
    bool contactShadows = true, ddgiEnabled = true;
    bool physicalAtmosphere = true;
    bool froxelFog = true;
    bool rvtEnabled = false;
    bool decalsEnabled = false;
    bool gpuCulling = false;
    bool parallaxOcclusion = true;
    bool cloudShadows = true;
    bool clusteredLights = true;
    bool autoExposure = true;
    float exposureEvBias = 0.0f, bloomScale = 1.0f, halationStrength = 0.28f;
    float lensFlareStrength = 0.18f, lutStrength = 0.65f, inkStrength = 0.25f;
    WeatherMode weather = WeatherMode::Rain;
    DofMode dofMode = DofMode::Off;
    float dofAperturePx = 5.5f, taaSharpen = 0.25f;
    bool showHud = true, vsync = true, fullscreen = false;
    bool dxrEnabled = true, taaEnabled = true;
    HdrMode hdrMode = HdrMode::Auto;
    unsigned launchWidth = 1600, launchHeight = 900;
    bool muteAudio = false, controllerRumble = true;
    bool operator==(const GameSettings&) const = default;
};

struct OpticalSlider {
    const char* key;
    float GameSettings::*field;
    float low, high;
};
inline constexpr OpticalSlider OpticalSliders[] = {
    {"exposureEvBias", &GameSettings::exposureEvBias, -1.5f, 1.5f},
    {"bloomScale", &GameSettings::bloomScale, 0, 2.5f},
    {"halationStrength", &GameSettings::halationStrength, 0, 0.8f},
    {"lensFlareStrength", &GameSettings::lensFlareStrength, 0, 0.45f},
    {"lutStrength", &GameSettings::lutStrength, 0, 1},
    {"inkStrength", &GameSettings::inkStrength, 0, 0.6f},
    {"dofAperturePx", &GameSettings::dofAperturePx, 2, 12},
    {"taaSharpen", &GameSettings::taaSharpen, 0, 0.6f},
    {"motionBlurStrength", &GameSettings::motionBlurStrength, 0, 1},
};

std::filesystem::path SettingsPath(const std::filesystem::path& executableDir);
GameSettings LoadSettings(const std::filesystem::path& path);
void SaveSettings(const std::filesystem::path& path, const GameSettings& settings);
std::vector<std::wstring> PendingRestartLabels(const GameSettings& applied, const GameSettings& current);
}
