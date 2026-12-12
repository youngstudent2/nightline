#include "Settings.h"
#include <Windows.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <optional>

namespace ww {
namespace {
struct Toggle { const char* key; bool GameSettings::*field; };
constexpr Toggle toggles[] = {
    {"contactShadows", &GameSettings::contactShadows}, {"ddgiEnabled", &GameSettings::ddgiEnabled},
    {"physicalAtmosphere", &GameSettings::physicalAtmosphere},
    {"froxelFog", &GameSettings::froxelFog},
    {"rvtEnabled", &GameSettings::rvtEnabled},
    {"decalsEnabled", &GameSettings::decalsEnabled},
    {"gpuCulling", &GameSettings::gpuCulling},
    {"parallaxOcclusion", &GameSettings::parallaxOcclusion},
    {"cloudShadows", &GameSettings::cloudShadows},
    {"clusteredLights", &GameSettings::clusteredLights},
    {"autoExposure", &GameSettings::autoExposure}, {"showHud", &GameSettings::showHud},
    {"vsync", &GameSettings::vsync}, {"fullscreen", &GameSettings::fullscreen},
    {"dxrEnabled", &GameSettings::dxrEnabled}, {"taaEnabled", &GameSettings::taaEnabled},
    {"dlssFrameGen", &GameSettings::dlssFrameGen}, {"vrsEnabled", &GameSettings::vrsEnabled},
    {"muteAudio", &GameSettings::muteAudio}, {"controllerRumble", &GameSettings::controllerRumble}
};
constexpr std::array<std::string_view, 3> hdrNames{"Auto", "ForceOn", "ForceOff"};
constexpr std::array<std::string_view, 3> dofNames{"Off", "AutoHover", "AlwaysOn"};

constexpr std::array<std::string_view, 4> upscaleNames{"Off", "Taau", "Fsr3", "Dlss"};
constexpr std::array<std::string_view, 5> qualityNames{"NativeAA", "Quality", "Balanced", "Performance", "Dynamic"};
constexpr std::array<std::string_view, 3> reflexNames{"Off", "On", "OnPlusBoost"};

std::string_view Trim(std::string_view s) {
    const auto first = s.find_first_not_of(" \r\t");
    return first == s.npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \r\t") - first + 1);
}

template<class T> std::optional<T> Parse(std::string_view s) {
    T result{};
    auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), result);
    if (error == std::errc{} && end == s.data() + s.size()) return result;
    return {};
}

template<class E> void ReadEnum(std::string_view value, const auto& names, E& field) {
    const auto found = std::find(names.begin(), names.end(), value);
    if (found != names.end()) field = static_cast<E>(found - names.begin());
}

void ReadSetting(GameSettings& settings, std::string_view key, std::string_view value) {
    for (const auto& [name, field] : toggles) {
        if (key != name) continue;
        if (value == "true" || value == "1") settings.*field = true;
        if (value == "false" || value == "0") settings.*field = false;
        return;
    }
    for (const auto& [name, field, low, high] : OpticalSliders) {
        if (key != name) continue;
        if (auto v = Parse<float>(value); v && std::isfinite(*v)) settings.*field = std::clamp(*v, low, high);
        return;
    }
    if (key == "upscaleQuality") ReadEnum(value, qualityNames, settings.upscaleQuality);
    if (key == "reflexMode") ReadEnum(value, reflexNames, settings.reflexMode);
    if (key == "weather") settings.weather = ParseWeatherMode(value).value_or(settings.weather);
    if (key == "dofMode") ReadEnum(value, dofNames, settings.dofMode);
    if (key == "hdrMode") ReadEnum(value, hdrNames, settings.hdrMode);
    if (key == "launchWidth" || key == "launchHeight") {
        if (auto v = Parse<int>(value))
            (key == "launchWidth" ? settings.launchWidth : settings.launchHeight) =
                static_cast<unsigned>(std::clamp(*v, 1, 16384));
    }
}
}

std::filesystem::path SettingsPath(const std::filesystem::path& dir) {
    std::filesystem::path probe = dir;
    for (int depth = 0; depth < 5 && !probe.empty(); ++depth) {
        if (std::filesystem::is_directory(probe / L"shaders")) return probe / L"settings.ini";
        if (!probe.has_parent_path() || probe.parent_path() == probe) break;
        probe = probe.parent_path();
    }
    return dir / L"settings.ini";
}

GameSettings LoadSettings(const std::filesystem::path& path) {
    GameSettings result;
    std::optional<UpscalerMode> explicitMode;
    std::ifstream file(path, std::ios::binary);
    for (std::string line; std::getline(file, line);) {
        std::string_view s(line);
        if (s.starts_with("\xEF\xBB\xBF")) s.remove_prefix(3);
        s = Trim(s.substr(0, s.find_first_of("#;")));
        const auto eq = s.find('=');
        if (eq == s.npos) continue;
        const auto key = Trim(s.substr(0, eq)), value = Trim(s.substr(eq + 1));
        if (key == "upscaler") {
            const auto it = std::find(upscaleNames.begin(), upscaleNames.end(), value);
            if (it != upscaleNames.end()) explicitMode = static_cast<UpscalerMode>(it - upscaleNames.begin());
        } else ReadSetting(result, key, value);
    }
    result.SetUpscaler(explicitMode.value_or(result.taaEnabled ? UpscalerMode::Taau : UpscalerMode::Off));
    return result;
}

void SaveSettings(const std::filesystem::path& path, const GameSettings& settings) {
    auto temp = path;
    temp += std::format(L".{}.{}.tmp", GetCurrentProcessId(), GetCurrentThreadId());
    try {
        std::ofstream out;
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out.open(temp, std::ios::binary | std::ios::trunc);
        out << "# WindwardWitch\n" << std::boolalpha;
        for (const auto& [key, field] : toggles) {
            const bool value = field == &GameSettings::taaEnabled ? settings.upscaler != UpscalerMode::Off : settings.*field;
            out << key << '=' << value << '\n';
        }
        for (const auto& slider : OpticalSliders)
            out << std::format("{}={}\n", slider.key, settings.*slider.field);
        out << "upscaler=" << upscaleNames.at(static_cast<size_t>(settings.upscaler))
            << "\nupscaleQuality=" << qualityNames.at(static_cast<size_t>(settings.upscaleQuality))
            << "\nreflexMode=" << reflexNames.at(static_cast<size_t>(settings.reflexMode)) << '\n';
        out << "weather=" << WeatherNames[static_cast<size_t>(settings.weather)] << "\n";
        out << "dofMode=" << dofNames.at(static_cast<size_t>(settings.dofMode))
            << "\nhdrMode=" << hdrNames.at(static_cast<size_t>(settings.hdrMode))
            << "\nlaunchWidth=" << settings.launchWidth << "\nlaunchHeight=" << settings.launchHeight << '\n';
        out.close();
        if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Save settings");
    } catch (...) {
        DeleteFileW(temp.c_str());
        throw;
    }
}

std::vector<std::wstring> PendingRestartLabels(const GameSettings& applied, const GameSettings& current) {
    std::vector<std::wstring> labels;
    if (applied.dxrEnabled != current.dxrEnabled) labels.emplace_back(L"DXR 硬件光追");
    if (applied.dlssFrameGen != current.dlssFrameGen) labels.emplace_back(L"DLSS 帧生成");
    if (applied.hdrMode != current.hdrMode) labels.emplace_back(L"HDR10 输出");
    if (applied.launchWidth != current.launchWidth || applied.launchHeight != current.launchHeight)
        labels.emplace_back(L"启动分辨率");
    return labels;
}
}
