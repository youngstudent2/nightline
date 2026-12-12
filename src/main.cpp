#include "audio/ProceduralAudio.h"
#include "core/Input.h"
#include "core/Types.h"
#include "core/Window.h"
#include "ui/InGameMenu.h"
#include "gameplay/NeonFlight.h"
#include "gameplay/PaceTrace.h"
#include "gameplay/PhotoInput.h"
#include "world/Airspace.h"
#include "world/WestCircuit.h"
#include "world/CitySpans.h"
#include "render/ShaderJobs.h"
#include "render/AtmosphereMath.h"
#include "render/WorldRenderer.h"
#include "world/CityWorld.h"
#include "world/IslandField.h"
#include "world/TimeOfDay.h"
#include "world/WeatherSystem.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <mutex>
#include <optional>
#include <streambuf>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace ww;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

class EngineLog : private std::streambuf {
public:
    explicit EngineLog(const fs::path& path) : file_(path, std::ios::app), out(this) {
        if (!file_) throw std::runtime_error("Cannot open engine.log");
        out << std::unitbuf;
    }
private:
    int_type overflow(int_type ch) override {
        if (traits_type::eq_int_type(ch, traits_type::eof())) return traits_type::not_eof(ch);
        const char value = traits_type::to_char_type(ch);
        std::cout.put(value);
        file_.put(value);
        return file_ ? ch : traits_type::eof();
    }
    std::streamsize xsputn(const char* data, std::streamsize size) override {
        std::cout.write(data, size);
        file_.write(data, size);
        return file_ ? size : 0;
    }
    int sync() override {
        std::cout.flush();
        file_.flush();
        return file_ ? 0 : -1;
    }

    std::ofstream file_;
public:
    std::ostream out;
};

class ComApartment {
public:
    ComApartment() { CheckHr(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "Initialize COM"); }
    ~ComApartment() { CoUninitialize(); }
    ComApartment(const ComApartment&) = delete;
    ComApartment& operator=(const ComApartment&) = delete;
};

struct Options {
    GameSettings settings;
    float startTime = 22.5f, settingsScroll = 0;
    bool explicitHour = false;
    InGameMenu::Screen initialMenu = InGameMenu::Screen::Closed;
    bool debugMv = false, debugLayer = false, help = false, demoRestart = false, previewXbox = false;
    fs::path capture, tour, stationarySeries;
    unsigned fgSmokeFrames = 0;
    bool switchSmoke = false, asyncQueues = true;
    bool rainbow = false;
    std::wstring smokeVista;
    bool race=false, drive=false, profile=false, west=false;
    unsigned steps=16, soakSeconds=0;
    fs::path replayDir;
    unsigned clipStart = 270;
    bool clip60 = false, watchParade = false;
    std::optional<unsigned> district;
    std::optional<float> photo;
    std::optional<bool> dof;
};

template<class T>
T Number(std::wstring_view input, const char* name) {
    T value{};
    const std::string ascii = Utf8(input);
    const auto result = std::from_chars(ascii.data(), ascii.data() + ascii.size(), value);
    if (result.ec != std::errc{} || result.ptr != ascii.data() + ascii.size()) {
        throw std::invalid_argument(std::string("Invalid value for ") + name);
    }
    return value;
}

Options ParseOptions(int argc, wchar_t** argv, const fs::path& executable) {
    Options options;
    // Capture flags cannot be option values (next() rejects leading "--"). Determine the
    // base configuration first, then apply only switches actually present on the command line.
    const std::span args(argv + 1, static_cast<size_t>(argc - 1));
    const bool captureMode = std::ranges::any_of(args, [](std::wstring_view a) {
        return a == L"--smoke-capture" || a == L"--capture-tour";
    });
    auto& s = options.settings;
    if (captureMode) s.showHud = false;
    else s = LoadSettings(SettingsPath(executable));
    bool widthSpecified = false, heightSpecified = false;
    for (int i = 1; i < argc; ++i) {
        const std::wstring_view flag = argv[i];
        const auto next = [&]() -> std::wstring_view {
            if (i + 1 >= argc || std::wstring_view(argv[i + 1]).starts_with(L"--")) {
                throw std::invalid_argument("Missing value after " + Utf8(flag));
            }
            return argv[++i];
        };
        if (flag == L"--width") {
            s.launchWidth = Number<unsigned>(next(), "--width");
            widthSpecified = true;
        } else if (flag == L"--height") {
            s.launchHeight = Number<unsigned>(next(), "--height");
            heightSpecified = true;
        }
        else if (flag == L"--start-time" || flag == L"--hour") { options.startTime = Number<float>(next(), "--start-time"); options.explicitHour = true; }
        else if (flag == L"--debug-layer" || flag == L"--debug") options.debugLayer = true;
        else if (flag == L"--dof" || flag == L"--no-dof") {
            options.dof = flag == L"--dof";
            s.dofMode = *options.dof ? DofMode::AutoHover : DofMode::Off;
        } else if (flag == L"--hdr") s.hdrMode = HdrMode::ForceOn;
        else if (flag == L"--no-hdr") s.hdrMode = HdrMode::ForceOff;
        else if (flag == L"--no-auto-exposure") s.autoExposure = false;
        else if (flag == L"--no-ink") s.inkStrength = 0;
        else if (flag == L"--no-flare") s.lensFlareStrength = 0;
        else if (flag == L"--rainbow") options.rainbow = true;
        else if (flag == L"--weather") {
            auto mode = ParseWeatherMode(Utf8(next()));
            if (!mode) throw std::invalid_argument("--weather expects clear, cloudy, rain, storm or snow");
            s.weather = *mode;
        }
        else if (flag == L"--smoke-vista") {
            options.smokeVista = next();
            if (options.smokeVista != L"aerial" && options.smokeVista != L"canal" &&
                options.smokeVista != L"east" && options.smokeVista != L"canyon" &&
                options.smokeVista != L"spire" && options.smokeVista != L"dusk" &&
                options.smokeVista != L"market" && options.smokeVista != L"lantern" &&
                options.smokeVista != L"broadway" && options.smokeVista != L"weststreet" &&
                options.smokeVista != L"kitchen" && options.smokeVista != L"ocean" && options.smokeVista != L"racer")
                throw std::invalid_argument("--smoke-vista expects aerial, canal, east, canyon, spire, dusk, market, lantern, broadway, weststreet, kitchen, ocean or racer");
        }
        else if (flag == L"--profile") options.profile = true;
        else if (flag == L"--borderless") s.fullscreen = true;
        else if (flag == L"--no-vsync") s.vsync = false;
        else if (flag == L"--mute") s.muteAudio = true;
        else if (flag == L"--no-contact-shadows") s.contactShadows = false;
        else if (flag == L"--no-physical-atmos") s.physicalAtmosphere = false;
        else if (flag == L"--no-froxel-fog") s.froxelFog = false;
        else if (flag == L"--no-gpu-cull") s.gpuCulling = false;
        else if (flag == L"--no-rvt") s.rvtEnabled = false;
        else if (flag == L"--no-decals") s.decalsEnabled = false;
        else if (flag == L"--no-async-queues") options.asyncQueues = false;
        else if (flag == L"--no-pom") s.parallaxOcclusion = false;
        else if (flag == L"--no-cloud-shadows") s.cloudShadows = false;
        else if (flag == L"--no-cluster-lights") s.clusteredLights = false;
        else if (flag == L"--no-ddgi") s.ddgiEnabled = false;
        else if (flag == L"--no-dxr") s.dxrEnabled = false;
        else if (flag == L"--reflex") {
            const auto mode = ParseReflexMode(next());
            if (!mode) throw std::invalid_argument("--reflex expects off, on or boost");
            s.reflexMode = *mode;
        } else if (flag == L"--dlss-fg" || flag == L"--no-dlss-fg") s.dlssFrameGen = flag == L"--dlss-fg";
        else if (flag == L"--fg-smoke-frames") {
            options.fgSmokeFrames = Number<unsigned>(next(), "--fg-smoke-frames");
            if (!options.fgSmokeFrames) throw std::invalid_argument("Expected positive --fg-smoke-frames");
        } else if (flag == L"--switch-smoke") options.switchSmoke = true;
        else if (flag == L"--stationary-series") options.stationarySeries = next();
        else if (flag == L"--no-taa") s.SetUpscaler(UpscalerMode::Off);
        else if (flag == L"--upscaler") {
            const auto mode = next();
            if (mode == L"off") s.SetUpscaler(UpscalerMode::Off);
            else if (mode == L"taau") s.SetUpscaler(UpscalerMode::Taau);
            else if (mode == L"fsr") s.SetUpscaler(UpscalerMode::Fsr3);
            else if (mode == L"dlss") s.SetUpscaler(UpscalerMode::Dlss);
            else throw std::invalid_argument("Unknown --upscaler mode");
        } else if (flag == L"--upscale-quality") {
            const auto quality = next();
            if (quality == L"native" || quality == L"dlaa") s.upscaleQuality = UpscaleQuality::NativeAA;
            else if (quality == L"quality") s.upscaleQuality = UpscaleQuality::Quality;
            else if (quality == L"balanced") s.upscaleQuality = UpscaleQuality::Balanced;
            else if (quality == L"performance") s.upscaleQuality = UpscaleQuality::Performance;
            else if (quality == L"dynamic") s.upscaleQuality = UpscaleQuality::Dynamic;
            else throw std::invalid_argument("Unknown --upscale-quality preset");
        } else if (flag == L"--motion-blur") {
            const auto strength = Number<float>(next(), "--motion-blur");
            if (!std::isfinite(strength) || strength < 0 || strength > 1)
                throw std::invalid_argument("--motion-blur expects a finite value between 0 and 1");
            s.motionBlurStrength = strength;
        } else if (flag == L"--vrs" || flag == L"--no-vrs") s.vrsEnabled = flag == L"--vrs";
        else if (flag == L"--debug-mv") options.debugMv = true;
        else if (flag == L"--show-hud") s.showHud = true;
        else if (flag == L"--xbox-preview") options.previewXbox=true;
        else if (flag == L"--show-pause-menu") options.initialMenu = InGameMenu::Screen::Pause;
        else if (flag == L"--show-settings-menu") options.initialMenu = InGameMenu::Screen::Settings;
        else if (flag == L"--settings-scroll") options.settingsScroll = Number<float>(next(), "--settings-scroll");
        else if (flag == L"--demo-restart-banner") options.demoRestart = true;
        else if (flag == L"--replay-dir") options.replayDir=next();
        else if (flag == L"--watch-parade") options.watchParade=true;
        else if (flag == L"--clip60") {
            options.clip60=true;
            options.clipStart=std::min(Number<unsigned>(next(),"--clip60"),6000u);
        }
        else if (flag == L"--soak") options.soakSeconds=std::clamp(Number<unsigned>(next(), "--soak"),1u,36000u);
        else if (flag == L"--home") options.initialMenu = InGameMenu::Screen::Home;
        else if (flag == L"--district") {
            options.district=Number<unsigned>(next(),"--district");
            if(*options.district>=NeonFlight::Districts.size())
                throw std::invalid_argument("Invalid district number");
        }
        else if (flag == L"--race") options.race = true;
        else if (flag == L"--west") options.west = true;
        else if (flag == L"--photo") options.photo=Number<float>(next(),"--photo");
        else if (flag == L"--drive") options.drive = true;
        else if (flag == L"--steps") options.steps = std::clamp(Number<unsigned>(next(), "--steps"),1u,18000u);
        else if (flag == L"--smoke-capture") {
            if (!options.capture.empty() || !options.tour.empty()) throw std::invalid_argument("Specify one capture mode");
            options.capture = next();
            if (_wcsicmp(options.capture.extension().c_str(), L".png") != 0) {
                throw std::invalid_argument(Utf8(flag) + " requires a .png output path");
            }
        } else if (flag == L"--capture-tour") {
            if (!options.capture.empty() || !options.tour.empty()) throw std::invalid_argument("Specify one capture mode");
            options.tour = next();
            if (options.tour.empty()) throw std::invalid_argument("--capture-tour requires an output directory");
        } else if (flag == L"--help") options.help = true;
        else throw std::invalid_argument("Unknown option " + Utf8(flag));
    }
    if(options.photo && (!std::isfinite(*options.photo) || options.capture.empty() || options.soakSeconds ||
                          options.drive || !options.replayDir.empty() || !options.smokeVista.empty()))
        throw std::invalid_argument("--photo angle requires a stationary --smoke-capture");
    if(options.district && (options.race || options.soakSeconds || !options.smokeVista.empty() || !options.tour.empty()))
        throw std::invalid_argument("Use --district only for free flight");
    if(options.clip60) {
        if(options.soakSeconds || options.replayDir.empty())
            throw std::invalid_argument("--clip60 requires --replay-dir and no --soak");
        options.steps=options.clipStart+481;
    }
    if(options.soakSeconds || !options.replayDir.empty()) {
        if(options.capture.empty() || options.initialMenu!=InGameMenu::Screen::Closed || !options.stationarySeries.empty() ||
           (!options.smokeVista.empty() && !options.clip60))
            throw std::invalid_argument("QA replay requires --smoke-capture FILE without a menu, vistas require --clip60");
        options.drive=options.smokeVista.empty();
        options.race=options.drive && !options.district;
        s.showHud=options.drive;
        s.dlssFrameGen=false;
    }
    if(options.watchParade) {
        if(options.district!=NeonFlight::Parade || options.capture.empty())
            throw std::invalid_argument("--watch-parade requires --district 6 and a capture");
        options.drive=false;
    }
    if (!options.tour.empty()) {
        if (!widthSpecified) s.launchWidth = 1280;
        if (!heightSpecified) s.launchHeight = 720;
        if (options.initialMenu != InGameMenu::Screen::Closed) throw std::invalid_argument("Menu previews use --smoke-capture");
    }
    if (!options.smokeVista.empty() && (options.capture.empty() || !options.stationarySeries.empty() ||
                                 options.initialMenu != InGameMenu::Screen::Closed))
        throw std::invalid_argument("--smoke-vista requires a scene smoke capture");
    constexpr unsigned maxSize = D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;
    if (!std::isfinite(options.settingsScroll)) throw std::invalid_argument("--settings-scroll must be finite");
    if (options.demoRestart && options.capture.empty()) throw std::invalid_argument("--demo-restart-banner requires a capture");
    if (!s.launchWidth || !s.launchHeight || s.launchWidth > maxSize || s.launchHeight > maxSize) {
        throw std::invalid_argument("Width and height must be within 1..16384");
    }
    if (!std::isfinite(options.startTime)) throw std::invalid_argument("--start-time must be finite");
    if ((options.switchSmoke || options.fgSmokeFrames) && captureMode)
        throw std::invalid_argument("Frame generation and live-switch smoke runs require interactive presentation");
    if (!options.stationarySeries.empty() && options.capture.empty())
        throw std::invalid_argument("--stationary-series requires --smoke-capture");
    return options;
}

fs::path ExecutableDirectory() {
    std::wstring path(512, L'\0');
    for (;;) {
        const DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!size) CheckHr(HRESULT_FROM_WIN32(GetLastError()), "Get executable location");
        if (size < path.size()) {
            path.resize(size);
            return fs::path(path).parent_path();
        }
        path.resize(path.size() * 2);
    }
}

std::wstring Timestamp() {
    SYSTEMTIME local{};
    GetLocalTime(&local);
    return std::format(L"{:04}{:02}{:02}-{:02}{:02}{:02}-{:03}", local.wYear, local.wMonth,
                       local.wDay, local.wHour, local.wMinute, local.wSecond, local.wMilliseconds);
}

float SurfaceElevation(XMFLOAT2 xz) {
    return std::max(0.0f, SampleIslandHeight(xz));
}

XMFLOAT3 PrimarySearchlightPos(const CityWorld& city) {
    if (!city.Searchlights().empty()) return city.Searchlights().front().position;
    return {0.0f, 320.0f, 225.0f};
}

struct LoadingProgress {
    std::atomic<float> fraction{0.0f};
    std::mutex mutex;
    std::wstring stage;

    void Set(float f, std::wstring s) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stage = std::move(s);
        }
        fraction.store(f, std::memory_order_release);
    }

    std::pair<float, std::wstring> Get() {
        const float f = fraction.load(std::memory_order_acquire);
        std::lock_guard<std::mutex> lock(mutex);
        return {f, stage};
    }
};

FlightState CityVistaFlight(const CityVista& vista, float t) {
    const float speed = 18.0f;
    const float offset = speed * (t - 1.0f);
    const float sx = std::sin(vista.witchYaw);
    const float sz = std::cos(vista.witchYaw);
    const float bob = 0.28f * std::sin(t * 2.4f);
    FlightState flight;
    flight.position = {vista.witchPos.x + sx * offset, vista.witchPos.y + bob, vista.witchPos.z + sz * offset};
    flight.velocity = {sx * speed, 0.28f * 2.4f * std::cos(t * 2.4f), sz * speed};
    flight.speed = XMVectorGetX(XMVector3Length(XMLoadFloat3(&flight.velocity)));
    XMStoreFloat3(&flight.forward, XMVector3Normalize(XMLoadFloat3(&flight.velocity)));
    flight.yaw = vista.witchYaw;
    flight.pitch = std::asin(std::clamp(flight.forward.y, -0.95f, 0.95f));
    flight.bank = 0.08f * std::sin(t * 1.3f);
    flight.turn = 0.0f;
    flight.windEnergy = 0.65f;
    flight.altitudeAGL = flight.position.y - SurfaceElevation({flight.position.x, flight.position.z});
    flight.skimFactor = 1.0f - world_detail::ramp(1.5f, 12.0f, flight.altitudeAGL);
    return flight;
}

void ApplyCameraPose(FrameConstants& frame, FXMVECTOR eye, FXMVECTOR forward, FXMVECTOR up, float fov) {
    const auto view = XMMatrixLookToLH(eye, forward, up);
    const auto proj = MakeReverseZPerspectiveFovLH(fov, frame.aspect);
    XMStoreFloat4x4(&frame.view, view);
    XMStoreFloat4x4(&frame.proj, proj);
    XMStoreFloat4x4(&frame.viewProj, view * proj);
    XMStoreFloat4x4(&frame.invViewProj, XMMatrixInverse(nullptr, view * proj));
    XMStoreFloat3(&frame.cameraPos, eye);
    XMStoreFloat3(&frame.cameraForward, forward);
    XMStoreFloat3(&frame.cameraRight, XMVector3Normalize(XMVector3Cross(up, forward)));
    XMStoreFloat3(&frame.cameraUp, up);
    frame.fovY = fov;
}

void ApplyCityVistaCamera(FrameConstants& frame, const CityVista& vista,
                          unsigned width, unsigned height) {
    const auto eye = XMLoadFloat3(&vista.pos);
    const auto target = XMLoadFloat3(&vista.target);
    const auto forward = XMVector3Normalize(target - eye);
    const auto worldUp = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    const auto right = XMVector3Normalize(XMVector3Cross(worldUp, forward));
    const auto up = XMVector3Cross(forward, right);
    frame.aspect = static_cast<float>(width) / static_cast<float>(height);
    frame.screenSize = {static_cast<float>(width), static_cast<float>(height)};
    frame.invScreenSize = {1.0f / frame.screenSize.x, 1.0f / frame.screenSize.y};
    ApplyCameraPose(frame, eye, forward, up, XMConvertToRadians(58.0f));
}

void HangarCamera(FrameConstants& frame, float t) {
    const float arc=.64f+.22f*std::sin(t*.24f);
    const auto pos=XMLoadFloat3(&frame.witchPos);
    const float distance=10.75f+.34f*std::cos(t*.33f);
    const auto eye=pos + XMVectorSet(-std::sin(arc)*distance,3.22f+.32f*std::sin(t*.46f),-std::cos(arc)*distance,0);
    const float angle=arc-std::atan(std::min(.26f,frame.aspect*.135f));
    const auto aim=XMVector3Normalize(XMVectorSet(std::sin(angle),-.20f,std::cos(angle),0));
    const auto side=XMVector3Normalize(XMVector3Cross(XMVectorSet(0,1,0,0),aim));
    ApplyCameraPose(frame,eye,aim,XMVector3Cross(aim,side),XMConvertToRadians(48.f));
}

struct OrbitCamera {
    PhotoInput inputFilter;
    bool active=false, hints=true;
    float azimuth=0, elevation=.265f, radius=12.4f, lens=47;

    void Begin(float angle) {
        *this=OrbitCamera{};
        active=true;
        azimuth=angle;
    }

    // Pause the flight clock while orbiting. Reuse the chase camera's
    // swept collision queries so the lens never looks through a building.
    bool Apply(const NeonFlight& pilot,FrameConstants& frame,const NeonInput& c,
               bool pad,int wheel,float dt) {
        const float x=pad?c.strafe:c.steer;
        const float y=pad?c.lift:c.pitch;
        azimuth=std::remainder(azimuth+x*dt*1.53f+c.mouseX*.004f,XM_2PI);
        elevation=std::clamp(elevation+y*dt*1.12f-c.mouseY*.0035f,-1.33f,1.43f);
        radius=std::clamp(radius*std::exp((c.brake-c.throttle)*dt*1.14f-.12f*wheel/WHEEL_DELTA),8.5f,43.f);
        lens=std::clamp(lens+(pad?c.steer:c.strafe)*dt*34.f,25.f,80.f);
        const auto back=XMVectorSet(-std::sin(azimuth)*std::cos(elevation),std::sin(elevation),
                                    -std::cos(azimuth)*std::cos(elevation),0);
        const auto right=XMVector3Normalize(XMVector3Cross(XMVectorSet(0,1,0,0),-back));
        const float distance=pilot.BoomLimit(back,radius);
        ApplyCameraPose(frame,XMLoadFloat3(&frame.witchPos)+back*distance,-back,
            XMVector3Cross(-back,right),XMConvertToRadians(lens));
        return distance<4.3f;
    }
};

void ShipPose(FrameConstants& f,const FlightState& state,const FrameConstants* last,bool hide) {
    const auto mat=XMMatrixRotationRollPitchYaw(-state.pitch,state.yaw,state.bank);
    XMStoreFloat4(&f.witchHeadRight,mat.r[0]);
    XMStoreFloat4(&f.witchHeadUp,mat.r[1]);
    XMStoreFloat4(&f.witchHeadForward,mat.r[2]);
    f.witchHeadUp.w = hide ? 1.f : 0.f;
    f.previousRight=last?last->witchHeadRight:f.witchHeadRight;
    f.previousForward=last?last->witchHeadForward:f.witchHeadForward;
    f.hudParams.w = state.boost;
    f.raceInfo.x = -1;
}

void ApplyWake(FrameConstants& frame, const FlightState& flight, bool reset) {
    frame.wakeWorldSize = 160.0f;
    constexpr float texel = 160.0f / 512.0f;
    frame.wakeCenterXZ = {std::round(flight.position.x / texel) * texel,
                          std::round(flight.position.z / texel) * texel};
    frame.wakeResetFlag = reset ? 1.0f : 0.0f;
    frame.hudParams.w = std::clamp(std::max({flight.throttle, flight.drift, flight.surge,
                                             std::abs(flight.rollRate) * 0.14f}),
                                   0.0f, 1.0f);
}

void ApplyFlight(FrameConstants& frame, const FlightState& flight) {
    frame.witchPos = flight.position;
    frame.witchSpeed = flight.speed;
    frame.witchForward = flight.forward;
    frame.witchAltitudeAGL = flight.altitudeAGL;
    frame.witchVel = flight.velocity;
    frame.witchSkimFactor = flight.skimFactor;
    frame.windEnergy = flight.windEnergy;
}

void ApplySceneEnvironment(FrameConstants& frame, XMFLOAT3 searchlightPos, const FlightState& flight,
                           float time, float windmillPhase, float cloudDrift, unsigned frameIndex) {
    const float duskGlow = std::clamp(1.0f - world_detail::ramp(0.05f, 0.36f, frame.sunDir.y), 0.0f, 1.0f);
    const float beaconGlow = 0.25f + 1.55f * duskGlow + 0.65f * frame.starVisibility;
    const float beamAngle = time * 0.48f + 0.65f;
    frame.lighthousePosAndGlow = {searchlightPos.x, searchlightPos.y, searchlightPos.z, beaconGlow};
    frame.lighthouseBeamDirAndNightGlow = {std::cos(beamAngle) * 0.65f, 0.58f, std::sin(beamAngle) * 0.65f, duskGlow};
    frame.windParams = {
        XMVectorGetX(XMVector3Length(XMLoadFloat3(&flight.windVelocity))),
        0.5f + 0.5f * std::sin(time * 0.72f),
        windmillPhase,
        cloudDrift
    };
    frame.renderParams = {static_cast<float>(frameIndex), flight.impactRecoil, 0.0f, 0.0f};
    frame.terrainAtlasMeta = {};
    frame.terrainAtlasState = {};
    frame.forestAtmos = {};
}

struct CpuFrameSample {
    double preRenderMs, wallMs;
    bool captured;

    static CpuFrameSample Finish(Clock::time_point start, Clock::time_point renderStart, bool captured) {
        const auto end = Clock::now();
        using Milliseconds = std::chrono::duration<double, std::milli>;
        return {Milliseconds(renderStart - start).count(), Milliseconds(end - start).count(), captured};
    }
};

void LogFrameTiming(std::ostream& log, const FrameTiming& gpu, std::span<const CpuFrameSample> cpu) {
    std::vector<double> preRenderMs, wallMs, wallWithoutCaptureMs;
    for (const auto& frame : cpu) {
        preRenderMs.push_back(frame.preRenderMs);
        wallMs.push_back(frame.wallMs);
        if (!frame.captured) wallWithoutCaptureMs.push_back(frame.wallMs);
    }
    log << "  Frame timing (ms)          avg       min       p95       p99       max   frames\n";
    const auto row = [&](const char* name, const FrameTiming& t) {
        log << std::format("  {:<20} {:9.3f} {:9.3f} {:9.3f} {:9.3f} {:9.3f} {:8}\n",
                           name, t.AverageMs(), t.minMs, t.p95Ms, t.p99Ms, t.maxMs, t.frames);
    };
    row("GPU", gpu);
    row("CPU pre-render", FrameTiming::FromSamples(preRenderMs));
    row("CPU wall", FrameTiming::FromSamples(wallMs));
    if (!wallWithoutCaptureMs.empty() && wallWithoutCaptureMs.size() < wallMs.size()) {
        row("CPU wall (no PNG)", FrameTiming::FromSamples(wallWithoutCaptureMs));
    }
}

void LogPassTiming(std::ostream& log, const DxContext::GpuTiming& timing, std::span<const double> worstVistaMs = {}) {
    log << "  GPU pass                avg ms   frame %   frames";
    if (!worstVistaMs.empty()) log << "   worst vista ms";
    log << '\n';
    for (UINT p = 0; p < DxContext::GpuPassCount; ++p) {
        const bool active = timing.passFrames[p] != 0;
        const double share = 100.0 * timing.passTotalMs[p] / timing.milliseconds;
        const auto name = DxContext::GpuPassName(static_cast<DxContext::GpuPass>(p));
        const auto average = active ? std::format("{:.3f}", timing.PassAverageMs(p)) : "--";
        auto row = std::format("  {:<20} {:>9} {:9.2f} {:8}", name, average, share, timing.passFrames[p]);
        if (!worstVistaMs.empty()) {
            row += std::format(" {:>15}", active ? std::format("{:.3f}", worstVistaMs[p]) : "--");
        }
        log << row << '\n';
    }
    if (timing.steadyDdgi.frames)
        log << std::format("  Ddgi (steady): {:.3f} ms over {} single-cascade frames\n",
                           timing.steadyDdgi.AverageMs(), timing.steadyDdgi.frames);
}

// Keep only nearby stalls in the view cone, sorted front to back. Frustum
// margins cover wind drift, and the volume fades before the range limit.
void FillKitchenLights(FrameConstants& f,std::span<const KitchenSteam> all) {
    f.marketInfo={};
    if(f.cameraPos.y>118) return;
    struct Hit { const KitchenSteam* source; float distance; };
    std::array<Hit,10> visible{};
    size_t count=0;
    for(const auto& source:all) {
        const auto d=XMLoadFloat3(&source.origin)-XMLoadFloat3(&f.cameraPos)+
                     XMLoadFloat3(&source.outward)*2.73f+XMVectorSet(0,3.44f,0,0);
        const float distance=XMVectorGetX(XMVector3Length(d));
        if(distance>210.f) continue;
        const float depth=XMVectorGetX(XMVector3Dot(d,XMLoadFloat3(&f.cameraForward)));
        if(depth< -9.f) continue;
        const float u=XMVectorGetX(XMVector3Dot(d,XMLoadFloat3(&f.cameraRight)));
        const float v=XMVectorGetX(XMVector3Dot(d,XMLoadFloat3(&f.cameraUp)));
        if(std::abs(u)*f.proj._11>depth+19.f || std::abs(v)*f.proj._22>depth+24.f) continue;
        size_t place=count;
        while(place && visible[place-1].distance>distance) {
            if(place<visible.size()) visible[place]=visible[place-1];
            --place;
        }
        if(place<visible.size()) visible[place]={&source,distance};
        count=std::min(count+1,visible.size());
    }
    f.marketInfo.x=static_cast<float>(count);
    for(size_t i=0;i<count;++i) {
        const auto& s=*visible[i].source;
        f.steamOrigin[i]={s.origin.x,s.origin.y,s.origin.z,visible[i].distance};
        f.steamAxis[i]={s.outward.x,0,s.outward.z,s.seed};
        f.steamColor[i]={s.tint.x,s.tint.y,s.tint.z,1};
    }
}

void ApplyOptics(FrameConstants& frame, const GameSettings& s, float dofStrength, WorldRenderer& world) {
    world.UpdateLightFocus(frame.cameraPos);
    FillKitchenLights(frame,world.World().Kitchens());
    frame.marketInfo.y=frame.time;
    frame.rtPhase3Params = {s.ddgiEnabled && frame.dxrEnabled > 0.5f ? 1.0f : 0.0f,
                            s.contactShadows ? 1.0f : 0.0f,
                            s.clusteredLights ? static_cast<float>(world.ActiveSceneLightCount()) : 0.f, 1.0f};
    frame.clusterParams = ClusterDepthParams();
    frame.phase5Params = {float(s.gpuCulling), float(s.parallaxOcclusion), float(s.rvtEnabled), float(s.decalsEnabled)};
    frame.rvtOriginAndSpan = {std::floor(frame.cameraPos.x / 16.f) * 16.f, 0,
                              std::floor(frame.cameraPos.z / 16.f) * 16.f, 256.f};
    frame.rvtGridParams = {16, 16, 128, 2};
    frame.atmosPhase4Params = {float(s.physicalAtmosphere), float(s.froxelFog), float(s.cloudShadows), 1.f};
    frame.froxelParams = FroxelDepthParams();
    frame.cloudShadowOrigin = CloudShadowSnap(frame.cameraPos);
    frame.postOpticalA.x = s.autoExposure ? 1.0f : 0.0f;
    frame.postOpticalA.y = s.exposureEvBias;
    frame.postOpticalA.z *= s.bloomScale;
    frame.postOpticalA.w = s.halationStrength;
    frame.postOpticalB.x = s.lensFlareStrength;
    frame.postOpticalB.w = s.dofAperturePx;
    frame.postOpticalC.x = s.inkStrength;
    frame.postOpticalD.w = s.lutStrength;
    frame.gradeMisc.y = s.taaSharpen;
    frame.postOpticalB.y = dofStrength;
    frame.postOpticalB.z = XMVectorGetX(XMVector3Length(XMLoadFloat3(&frame.cameraPos) - XMLoadFloat3(&frame.witchPos)));
}

int CaptureTour(const Options& options, Window& window, DxContext& renderer, WorldRenderer& world,
                std::ostream& log) {
    if (!options.tour.empty()) fs::create_directories(options.tour);
    const unsigned frames = options.clip60 ? options.steps : 60;
    if (options.clip60) fs::create_directories(options.replayDir);
    constexpr float dt = 1.0f / 60.0f;
    DxContext::GpuTiming aggregate{};
    std::array<double, DxContext::GpuPassCount> worstVistaMs{};
    std::vector<double> allGpuFrameMs;
    std::ofstream gpuSamples;
    if (options.profile && !options.tour.empty()) {
        gpuSamples.open(options.tour / "gpu-frame-times.csv");
        if (!gpuSamples) throw std::runtime_error("Cannot write capture tour GPU timings");
        gpuSamples << "vista,sample,gpu_ms\n";
    }
    std::vector<CpuFrameSample> cpu;

    const XMFLOAT3 searchlightPos = PrimarySearchlightPos(world.World());
    const auto vistas = world.World().Vistas();
    if (vistas.empty()) throw std::runtime_error("CityWorld manifest contains no vistas");

    const auto renderVista = [&](const CityVista& vista) {
        const float hour = (options.explicitHour && !options.smokeVista.empty()) ? options.startTime : vista.hour;
        const TimeOfDay clock(hour);
        WeatherSystem weather;
        const std::wstring wideName(vista.name.begin(), vista.name.end());
        const fs::path output = options.smokeVista.empty() ? options.tour / (wideName + L".png") : options.capture;

        float windmillPhase = 0.0f;
        float cloudDrift = 0.0f;
        const size_t firstFrame = cpu.size();
        for (unsigned i = 0; i < frames; ++i) {
            const auto start = options.profile ? Clock::now() : Clock::time_point{};
            if (!window.PumpMessages()) throw std::runtime_error("Tour window closed before all vistas were captured");
            const float t = static_cast<float>(i + 1) * dt;
            const auto flight = CityVistaFlight(vista, t);
            windmillPhase += dt * 0.62f;
            cloudDrift += dt * 6.5f;
            FrameConstants frame{};
            ApplyCityVistaCamera(frame, vista, renderer.Width(), renderer.Height());
            clock.Apply(frame);
            ApplyFlight(frame, flight);
            ShipPose(frame,flight,nullptr,false);
            frame.time = t;
            frame.dt = dt;
            frame.dxrEnabled = renderer.DxrEnabled() ? 1.0f : 0.0f;
            ApplySceneEnvironment(frame, searchlightPos, flight, t, windmillPhase, cloudDrift, i);
            ApplyWake(frame, flight, i == 0);
            if (i == 0) weather.SetImmediate(options.settings.weather, frame.sunDir.y, options.rainbow);
            weather.Update(dt, options.settings.weather, frame.cameraPos, frame.sunDir.y, t, frame.cameraForward);
            weather.Apply(frame);
            ApplyOptics(frame, options.settings, options.dof.value_or(false) ? 0.85f : 0.0f, world);

            fs::path capture = i + 1 == frames ? output : fs::path{};
            if (options.clip60 && i>=options.clipStart && i<options.clipStart+480)
                capture=options.replayDir/std::format(L"motion-{:03d}.png",i-options.clipStart);
            const auto renderStart = options.profile ? Clock::now() : Clock::time_point{};
            if (!renderer.Render(frame, capture, {}, !capture.empty() || i + 4 >= frames)) {
                throw std::runtime_error("Tour PNG export failed");
            }
            if (options.profile) cpu.push_back(CpuFrameSample::Finish(start, renderStart, !capture.empty()));
        }
        const auto firstGpuSample = allGpuFrameMs.size();
        const auto timing = renderer.TakeGpuTiming(options.profile ? &allGpuFrameMs : nullptr);
        if (gpuSamples.is_open()) {
            for (size_t i = firstGpuSample; i < allGpuFrameMs.size(); ++i)
                gpuSamples << std::format("{},{},{:.6f}\n", vista.name, i - firstGpuSample + 1, allGpuFrameMs[i]);
        }
        if (timing.frames != frames || timing.milliseconds <= 0.0) throw std::runtime_error("Incomplete GPU timing");
        aggregate.milliseconds += timing.milliseconds;
        aggregate.frames += timing.frames;
        const auto flight = CityVistaFlight(vista, frames * dt);
        log << std::format("{} at {:.2f}h, pos=({:.0f}, {:.1f}, {:.0f}) ({:.1f}m AGL), {} frames, "
                           "{:.3f} GPU ms/frame ({:.1f} GPU FPS)\n",
                           vista.name, hour, flight.position.x, flight.position.y, flight.position.z,
                           flight.altitudeAGL, timing.frames,
                           timing.AverageMs(), 1000.0 / timing.AverageMs());
        if (options.profile) {
            LogFrameTiming(log, timing, std::span{cpu}.subspan(firstFrame));
            LogPassTiming(log, timing);
            for (UINT p = 0; p < DxContext::GpuPassCount; ++p) {
                aggregate.passTotalMs[p] += timing.passTotalMs[p];
                aggregate.passFrames[p] += timing.passFrames[p];
                worstVistaMs[p] = std::max(worstVistaMs[p], timing.PassAverageMs(p));
            }
        }
    };

    if (!options.smokeVista.empty()) {
        const auto name=Utf8(options.smokeVista);
        const auto selected=std::find_if(vistas.begin(),vistas.end(),[&](const auto& candidate) {
            return candidate.name==name;
        });
        if(selected==vistas.end()) throw std::invalid_argument("Vista missing from this city: "+name);
        renderVista(*selected);
        return renderer.ReportValidation() == 0 ? 0 : 1;
    }

    for (const auto& vista : vistas) {
        renderVista(vista);
    }

    log << std::format("Capture tour average: {:.3f} GPU ms/frame ({:.1f} GPU FPS) over {} frames ({} vistas)\n",
                       aggregate.AverageMs(), 1000.0 / aggregate.AverageMs(), aggregate.frames, vistas.size());
    if (options.profile) {
        log << std::format("{}-Vista Aggregate Per-Pass Table\n", vistas.size());
        LogFrameTiming(log, FrameTiming::FromSamples(allGpuFrameMs), cpu);
        LogPassTiming(log, aggregate, worstVistaMs);
    }
    return renderer.ReportValidation() == 0 ? 0 : 1;
}

int Run(const Options& options, const fs::path& executable, std::ostream& log) {
    ComApartment com;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const auto loadStart = Clock::now();
    Input input;
    GameSettings settings = options.settings;
    const bool fixedResolution = !options.capture.empty() || !options.tour.empty();
    // The two presentation tests still submit through the real swap chain.
    // Keep QA windows, sound and persistent state separate from normal play.
    const bool presentationTest=options.switchSmoke || options.fgSmokeFrames!=0;
    if(presentationTest) {
        settings.fullscreen=false;
        settings.muteAudio=true;
    }
    Window window(input, settings.launchWidth, settings.launchHeight, false, fixedResolution || presentationTest);
    if (!fixedResolution && settings.fullscreen) window.ToggleFullscreen();
    // Windows may constrain an overlapped client to the monitor work area.
    // Render automated captures at their requested resolution independently of presentation scaling.
    const unsigned width = !fixedResolution && window.Width() ? window.Width() : settings.launchWidth;
    const unsigned height = !fixedResolution && window.Height() ? window.Height() : settings.launchHeight;
    const bool gpuTiming = options.profile || !options.tour.empty() || !options.capture.empty();
    const HWND hwnd = window.Handle();
    window.ShowLoading(0.01f, L"准备启动…");
    (void)window.PumpMessages();

    NeonFlight pilot, reservePilot;
    PaceTrace pace, reservePace;
    bool west=false;
    const auto selectCourse=[&](bool useWest) {
        if(west==useWest) return;
        std::swap(pilot,reservePilot);
        std::swap(pace,reservePace);
        west=useWest;
    };
    bool chaseRecord=true;
    std::unique_ptr<WorldRenderer> scene;
    std::optional<DxContext> rendererOpt;
    WorldRenderer* worldPtr = nullptr;

    LoadingProgress progress;
    std::atomic<bool> done{false};
    std::exception_ptr loadError;

    std::thread loader([&]() {
        try {
            progress.Set(0.06f,L"生成雾港建筑与飞行航道…");
            scene = std::make_unique<WorldRenderer>();
            worldPtr = scene.get();
            log << std::format("Loaded CityWorld: {} meshes, {} colliders, {} wind tunnels, {} lights, {} vistas\n",
                               worldPtr->World().Meshes().size(),
                               worldPtr->World().Colliders().size(),
                               worldPtr->World().WindTunnels().size(),
                               worldPtr->World().Lights().size(),
                               worldPtr->World().Vistas().size());

            pilot.Configure(CanalCircuit, worldPtr->World().Colliders(),
                (fixedResolution || presentationTest) ? fs::path{} : executable.parent_path()/L"nightline.best");
            pace.Configure(pilot, (fixedResolution || presentationTest) ? fs::path{} : executable.parent_path()/L"nightline.ghost");
            reservePilot.Configure(WestCircuit,worldPtr->World().Colliders(),
                (fixedResolution || presentationTest) ? fs::path{} : executable.parent_path()/L"west.best");
            reservePace.Configure(reservePilot,(fixedResolution || presentationTest) ? fs::path{} : executable.parent_path()/L"west.ghost");
            selectCourse(options.west);
            pilot.Start(options.race);
            if(options.district) pilot.Visit(*options.district);
            pace.Start(pilot);

            progress.Set(0.42f, L"编译着色器…");
            const auto jobs = StartupShaderJobs();
            const auto prewarmStart = Clock::now();
            const auto cacheStats = PrewarmShaderCache(executable, jobs, [&](unsigned doneCount, unsigned totalCount) {
                const float frac = 0.42f + 0.46f * (static_cast<float>(doneCount) / static_cast<float>(std::max(1u, totalCount)));
                progress.Set(frac, std::format(L"编译着色器 ({}/{})…", doneCount, totalCount));
            });
            const double prewarmMs = std::chrono::duration<double, std::milli>(Clock::now() - prewarmStart).count();
            log << std::format("Shader cache: {} compiled, {} from disk, {} failed in {:.1f} ms\n",
                               cacheStats.compiled, cacheStats.fromDisk, cacheStats.failed, prewarmMs);

            progress.Set(0.90f, L"初始化 GPU 与上传城市…");
            rendererOpt.emplace(hwnd, width, height, options.debugLayer, executable, log,
                                std::move(scene), gpuTiming, settings.dxrEnabled, settings.taaEnabled,
                                settings.vsync, settings.hdrMode, settings.upscaler, settings.upscaleQuality,
                                settings.reflexMode, settings.dlssFrameGen, fixedResolution, options.asyncQueues);
            rendererOpt->SetMotionBlurStrength(settings.motionBlurStrength);
            rendererOpt->SetVrsEnabled(settings.vrsEnabled);
            rendererOpt->SetDebugMv(options.debugMv);

            progress.Set(1.0f, L"完成");
        } catch (...) {

            loadError = std::current_exception();
        }
        done.store(true, std::memory_order_release);
    });

    bool cancel = false;
    while (!done.load(std::memory_order_acquire)) {
        if (!window.PumpMessages() || window.Closing()) cancel = true;
        auto [f, s] = progress.Get();
        window.ShowLoading(f, s);
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 16, QS_ALLINPUT);
    }
    loader.join();
    if (loadError) {
        window.Hide();
        rendererOpt.reset();
        std::rethrow_exception(loadError);
    }
    if (cancel) {
        window.Hide();
        rendererOpt.reset();
        return 0;
    }

    auto& renderer = *rendererOpt;
    auto& world = *worldPtr;
    window.EndLoading();
    const double loadMs = std::chrono::duration<double, std::milli>(Clock::now() - loadStart).count();
    log << std::format("Loading finished in {:.1f} ms\n", loadMs);

    if (!options.tour.empty() || !options.smokeVista.empty()) {
        log << (options.tour.empty() ? "Mode: scenic smoke capture, client: " : "Mode: capture tour, client: ") << renderer.Width() << 'x' << renderer.Height() << '\n';
        try {
            const int tourResult = CaptureTour(options, window, renderer, world, log);
            window.Hide();
            renderer.WaitForGpu();
            return tourResult;
        } catch (...) {
            window.Hide();
            renderer.ReportValidation();
            throw;
        }
    }


    TimeOfDay clock(options.startTime);
    clock.SetPaused(true);
    WeatherSystem weather;
    auto previous = Clock::now();
    const bool automated = !options.capture.empty();
    ProceduralAudio audio(settings.muteAudio || automated);
    auto audioStatus = audio.GetStatus();
    InGameMenu menu(settings, &renderer.Capabilities());
    menu.District(NeonFlight::Districts[pilot.DistrictIndex()].name);
    menu.Resize(width, height);
    const auto bestTimes=[&]() {
        return std::pair{(west?reservePilot:pilot).Race().best,(west?pilot:reservePilot).Race().best};
    };
    menu.Courses(west,WestCircuit.size(),bestTimes().first,bestTimes().second);
    const bool launch = !automated && !options.district && !options.switchSmoke && !options.fgSmokeFrames && !options.race &&
        options.initialMenu == InGameMenu::Screen::Closed;
    menu.Stats(pilot.Race(),pace.SaveFailed());
    menu.Show(launch ? InGameMenu::Screen::Home : options.initialMenu, options.settingsScroll);
    input.SetUiMode(menu.IsOpen());
    if (options.demoRestart) {
        settings.dlssFrameGen = !settings.dlssFrameGen;
        settings.dxrEnabled = !settings.dxrEnabled;
        settings.muteAudio = !settings.muteAudio;
    }
    const auto configPath = automated ? fs::path{} : SettingsPath(executable);
    if (!automated) {
        constexpr const char* hdrNames[] = {"auto", "on", "off"};
        log << std::format("Startup settings: {}x{}, DXR {}, TAA {}, HDR {}, mute {}\n",
            settings.launchWidth, settings.launchHeight, settings.dxrEnabled, settings.taaEnabled,
            hdrNames[static_cast<int>(settings.hdrMode)], settings.muteAudio);
    }
    bool gamepad = automated && options.previewXbox;
    menu.SetGamepad(gamepad);
    bool savePending = false;
    float flightTime = 0;
    float paradeStart = 0;
    float dofStrength = 0;
    float elapsed = 0.0f;
    float windmillPhase = 0.0f;
    float cloudDrift = 0.0f;
    FrameConstants lastPose{};
    bool reset=true, previousPresentation=false;
    OrbitCamera photo;
    float screenshotNotice=0;
    if(options.photo) {
        photo.Begin(XMConvertToRadians(*options.photo));
        photo.hints=false;
    }
    unsigned frames = 0;
    unsigned lap=0, lapFrame=0;
    const auto qaStart=Clock::now();
    if(!options.replayDir.empty()) fs::create_directories(options.replayDir);
    std::vector<CpuFrameSample> cpu;
    std::optional<FrameConstants> stationary;
    unsigned captureFrames = !options.stationarySeries.empty() ? 82u : options.steps;
    if (!options.stationarySeries.empty()) fs::create_directories(options.stationarySeries);
    const XMFLOAT3 searchlightPos = PrimarySearchlightPos(world.World());

    log << "Mode: " << (automated ? "smoke capture" : "interactive")
        << ", start time: " << options.startTime
        << "h, display size: " << renderer.Width() << 'x' << renderer.Height() << '\n';
    if (audioStatus == ProceduralAudio::Status::Muted) log << "Procedural audio muted\n";
    if (audioStatus == ProceduralAudio::Status::Unavailable) log << "XAudio2 output unavailable\n";
    if (audioStatus == ProceduralAudio::Status::Playing) log << "XAudio2 procedural stereo at 48000 Hz\n";
    try {
        while (!window.Closing()) {
            // Finite background endurance run. A 30 Hz fixed simulation and
            // limited presentation cadence exercise the complete GPU pipeline
            // while leaving most of the desktop GPU budget free.
            if(options.soakSeconds) {
                std::this_thread::sleep_until(qaStart+std::chrono::milliseconds(1000ull*frames/15));
                const double seconds=std::chrono::duration<double>(Clock::now()-qaStart).count();
                captureFrames=seconds>=options.soakSeconds ? frames+1 : frames+2;
                if(frames%450==0) log<<std::format("Endurance {:.2f}s / {}s, {} frames, {} laps, gate {}, speed {:.1f} m/s\n",
                    seconds,options.soakSeconds,frames,lap,pilot.Race().next,pilot.State().speed);
                if(pilot.Race().finished) {
                    pilot.Start(true);
                    pace.Start(pilot);
                    menu.Show(InGameMenu::Screen::Closed);
                    flightTime=0;
                    reset=true;
                    lapFrame=0;
                    if (lap%3==0) settings.weather=CycleWeather(settings.weather);
                    if (lap%5==0) clock.SetHours(std::fmod(clock.Hours()+1.5f,24.f));
                }
                if (flightTime>(west?180.f:52.f)) throw std::runtime_error("Endurance lap timed out");
            }
            const auto start = options.profile ? Clock::now() : Clock::time_point{};
            renderer.BeginFrame();
            input.BeginFrame();
            if (!window.PumpMessages()) break;
            const auto now = Clock::now();
            const float wallSeconds = std::chrono::duration<float>(now - previous).count();
            const float dt = automated ? 1.0f / (options.soakSeconds ? 30.0f : 60.0f) : std::clamp(wallSeconds, 0.0f, 0.05f);
            previous = now;
            fs::path capture;
            screenshotNotice=std::copysign(std::max(0.f,std::abs(screenshotNotice)-dt),screenshotNotice);
            const bool wasOpen = menu.IsOpen();
            bool weatherPreview=false;
            const bool wasPhoto=photo.active;
            if (!automated) {
                if (!window.Minimized()) menu.Resize(window.Width(), window.Height());
                if(!presentationTest) input.PollGamepads();
                if (gamepad != input.usingGamepad) {
                    gamepad = input.usingGamepad;
                    log << "Input device: " << (gamepad ? "XInput" : "keyboard/mouse") << '\n';
                }
                const GameSettings before = settings;
                menu.Stats(pilot.Race(),pace.SaveFailed());
                menu.SetGamepad(gamepad);
                bool quit = false;
                if (!wasOpen && (!input.Focused() || input.GamepadLost()) && !options.switchSmoke && !options.fgSmokeFrames)
                {
                    photo.active=false;
                    menu.Show(InGameMenu::Screen::Pause);
                }
                else if(!wasOpen && (input.JustPressed('F') || input.GamepadJustPressed(XINPUT_GAMEPAD_BACK))) {
                    if(photo.active) photo.active=false;
                    else {
                        photo.Begin(pilot.State().yaw);
                        photo.inputFilter.Begin(input.Racer(),gamepad);
                    }
                }
                else if(photo.active) {
                    if(input.JustPressed(VK_ESCAPE) || input.GamepadJustPressed(XINPUT_GAMEPAD_B) ||
                       input.GamepadJustPressed(XINPUT_GAMEPAD_START)) photo.active=false;
                    else if(input.JustPressed('H') || input.GamepadJustPressed(XINPUT_GAMEPAD_Y))
                        photo.hints=!photo.hints;
                }
                else if (input.JustPressed(VK_ESCAPE) || input.GamepadJustPressed(XINPUT_GAMEPAD_START)) menu.Back();
                else if (wasOpen) quit = menu.Update(input, settings, clock, dt);
                else {
                    if (input.JustPressed(VK_F2) || input.GamepadJustPressed(XINPUT_GAMEPAD_LEFT_SHOULDER)) {
                        if (pilot.Visit(pilot.NextDistrict())) {
                            menu.District(NeonFlight::Districts[pilot.DistrictIndex()].name);
                            if(pilot.DistrictIndex()==NeonFlight::Parade) paradeStart=elapsed;
                            flightTime=0;
                            reset=true;
                        }
                    }
                    if (input.JustPressed('R') || input.GamepadJustPressed(XINPUT_GAMEPAD_X)) {
                        pilot.Recover();
                        if(pilot.DistrictIndex()==NeonFlight::Parade) paradeStart=elapsed;
                        reset=true;
                    }
                    if (input.JustPressed('G') || input.GamepadJustPressed(XINPUT_GAMEPAD_DPAD_UP))
                        chaseRecord = !chaseRecord;
                    if (input.JustPressed('U')) settings.weather = CycleWeather(settings.weather);
                    if (input.JustPressed('K')) settings.dofMode =
                        settings.dofMode == DofMode::Off ? DofMode::AutoHover : DofMode::Off;
                    if (input.JustPressed('H') || input.GamepadJustPressed(XINPUT_GAMEPAD_DPAD_DOWN))
                        settings.showHud = !settings.showHud;
                }
                if (auto action = menu.ConsumeAction(); action != InGameMenu::Action::None) {
                    selectCourse(menu.West());
                    pilot.Start(action == InGameMenu::Action::Race);
                    const auto visit=action==InGameMenu::Action::Parade ? NeonFlight::Parade : 0;
                    if(pilot.Visit(visit)) menu.District(NeonFlight::Districts[visit].name);
                    if(visit==NeonFlight::Parade) paradeStart=elapsed;
                    pace.Start(pilot);
                    reset=true;
                    flightTime=0.f;
                }
                weatherPreview=menu.IsOpen() && settings.weather!=before.weather;
                if (menu.IsOpen() != wasOpen || photo.active!=wasPhoto) {
                    input.ReleaseMouse(window.Handle());
                    input.SetUiMode(menu.IsOpen());
                }
                if (input.FullscreenPressed()) settings.fullscreen = !settings.fullscreen;
                if (settings.fullscreen != window.IsFullscreen()) window.ToggleFullscreen();
                if (settings.muteAudio != before.muteAudio) audio.SetMuted(settings.muteAudio);
                if (settings.vsync != before.vsync) renderer.SetVsync(settings.vsync);
                if (settings.upscaler != before.upscaler || settings.upscaleQuality != before.upscaleQuality)
                    renderer.SetUpscalerConfig(settings.upscaler, settings.upscaleQuality);
                if (settings.reflexMode != before.reflexMode) renderer.SetReflexMode(settings.reflexMode);
                if (settings.vrsEnabled != before.vrsEnabled) renderer.SetVrsEnabled(settings.vrsEnabled);
                if (settings.motionBlurStrength != before.motionBlurStrength) renderer.SetMotionBlurStrength(settings.motionBlurStrength);
                if (!presentationTest && settings != before) savePending = true;
                if (savePending) {
                    try {
                        SaveSettings(configPath, settings);
                        savePending = false;
                        menu.SaveFailed(false);
                    } catch (const std::exception& error) {
                        log << "Saving settings failed: " << error.what() << '\n';
                        menu.SaveFailed(true);
                    }
                }
                if (quit) { window.RequestClose(); break; }
                if (input.JustPressed(VK_F5)) renderer.ReloadShaders();
                if (input.JustPressed(VK_F12) || (photo.active && input.GamepadJustPressed(XINPUT_GAMEPAD_X))) {
                    capture = executable.parent_path() / L"captures" / (L"screenshot-" + Timestamp() + L".png");
                }
            } else if (frames + 1 == captureFrames) {
                capture = options.capture;
            }
            if (!options.replayDir.empty() && (lap==0 || options.clip60) && capture.empty()) {
                const unsigned tick=options.soakSeconds ? frames*2 : frames;
                const unsigned stride=options.clip60 ? 1 : 6;
                const auto from=options.clipStart;
                if(tick>=from && tick<from+480 && (tick-from)%stride==0)
                    capture=options.replayDir/std::format(L"motion-{:03d}.png",(tick-from)/stride);
            }
            if (options.soakSeconds && !options.replayDir.empty() && capture.empty()) {
                if ((lap==1 && (lapFrame==149 || lapFrame==244)) || (lap%5==0 && lapFrame==293))
                    capture=options.replayDir/std::format(L"lap-{:03d}-{}.png",lap,lapFrame);
            }
            if (window.Minimized() && !automated) {
                audio.Update(pilot,true);
                input.SetRumble(0,0);
                WaitMessage();
                continue;
            }
            if (!automated) renderer.Resize(window.Width(), window.Height());
            if (options.switchSmoke && frames == 32)
                capture = executable.parent_path() / L"captures/p2b_switch_screenshot.png";
            if (options.switchSmoke && frames % 6 == 0 && frames <= 36) {
                constexpr UpscalerMode modes[]{UpscalerMode::Dlss, UpscalerMode::Fsr3, UpscalerMode::Taau,
                    UpscalerMode::Off, UpscalerMode::Dlss, UpscalerMode::Dlss, UpscalerMode::Dlss};
                constexpr UpscaleQuality qualities[]{UpscaleQuality::Quality, UpscaleQuality::Balanced,
                    UpscaleQuality::Performance, UpscaleQuality::NativeAA, UpscaleQuality::Dynamic,
                    UpscaleQuality::NativeAA, UpscaleQuality::Quality};
                const auto step = frames / 6;
                renderer.SetUpscalerConfig(modes[step], qualities[step]);
                renderer.SetReflexMode(static_cast<ReflexMode>(step % 3));
                renderer.SetVrsEnabled(step % 2 == 1);
                renderer.SetMotionBlurStrength(step % 2 ? 0.5f : 0.0f);
                if (step == 1 || step == 4)
                    SetWindowPos(hwnd, nullptr, 0, 0, step == 1 ? 1400 : 1600, step == 1 ? 850 : 950,
                                 SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);
                if (step == 4) settings.showHud = false;
                if (step == 6) settings.showHud = true;
                if (step == 2) menu.Show(InGameMenu::Screen::Settings, 700);
                if (step == 3) menu.Show(InGameMenu::Screen::Closed);
                log << "Live switch step " << step << " active=" << int(renderer.ActiveUpscaler()) << '\n';
            }
            const bool paused = menu.IsOpen() || stationary.has_value() || photo.active || wasPhoto;
            const float dtSim = paused ? 0.0f : dt;
            auto controls = automated || presentationTest || paused || wasOpen ? NeonInput{} : input.Racer();
            if((automated || presentationTest) && options.drive && !paused) {
                if(pilot.Race().active && !pilot.Race().finished) {
                    const auto point = pilot.Course()[pilot.Race().next];
                    const auto& vehicle = pilot.State();
                    const float heading=std::atan2(point.x-vehicle.position.x,point.z-vehicle.position.z);
                    controls.steer=std::clamp(3.f*std::remainder(heading-vehicle.yaw,XM_2PI),-1.f,1.f);
                }
                controls.throttle=options.district ? .372f : 1.f;
                controls.boost=!options.district && (!options.soakSeconds || lap%2==0);
                controls.switchView=options.soakSeconds && lap%4==2 && (lapFrame==232 || lapFrame==460);
            }
            if(automated && options.debugMv) controls.steer=.26f;
            const bool presentation=menu.InHangar();
            const float envDt = paused && !presentation ? 0.f : dt;
            elapsed += envDt;
            windmillPhase += envDt*.58f;
            cloudDrift += envDt*6.8f;
            flightTime += dtSim;
            const bool finished=pilot.Race().finished;
            if (!paused) {
                pilot.Update(controls,dtSim);
                pace.Update(pilot);
            }
            ++lapFrame;
            if (!finished && pilot.Race().finished) {
                ++lap;
                if (pace.SaveFailed()) log << "Pace recording could not be saved.\n";
                if (const auto delta=pace.Delta()) log << std::format("PB split {:+.3f} s\n", *delta);
                log << std::format("Finished lap {} in {:.3f}s, {} of {} perfect, penalty {:.1f}s, weather {}, hour {:.1f}\n",
                    lap,pilot.Race().elapsed,pilot.Race().perfectCount,pilot.Race().next,pilot.Race().penalty,
                    WeatherNames[static_cast<int>(settings.weather)],clock.Hours());
                if(options.soakSeconds && pilot.Race().next!=pilot.Course().size())
                    throw std::runtime_error("Incomplete lap");
                menu.Stats(pilot.Race(),pace.SaveFailed());
                menu.BestTimes(bestTimes().first,bestTimes().second);
                menu.Show(InGameMenu::Screen::Results);
                input.ReleaseMouse(hwnd);
                input.SetUiMode(true);
            }
            const auto& state=pilot.State();
            const auto& race=pilot.Race();
            clock.Update(dtSim, automated||paused?0.f:input.Flight().scrub,!automated && !paused && input.JustPressed('P'));
            if (!automated && !presentationTest) {
                if(paused || !settings.controllerRumble) input.SetRumble(0,0);
                else input.SetRumble(state.impactRecoil*.9f+state.boost*.16f, race.flash*.3f+state.impactRecoil*.74f);
            }
            FrameConstants frame{};
            clock.Apply(frame);
            pilot.Apply(frame, renderer.Width(), renderer.Height(), settings.showHud && !menu.IsOpen());
            if(presentation) {
                frame.witchPos.y += .12f*std::sin(elapsed*1.67f);
                HangarCamera(frame,elapsed);
            }
            frame.time = elapsed;
            frame.dt = envDt;
            frame.dxrEnabled = renderer.DxrEnabled() ? 1.0f : 0.0f;
            ApplySceneEnvironment(frame, searchlightPos, state, elapsed, windmillPhase, cloudDrift, frames);
            ApplyWake(frame,state,reset);
            bool hideHull=pilot.NoseView() && !presentation;
            if(photo.active) {
                hideHull=photo.Apply(pilot,frame,automated?NeonInput{}:photo.inputFilter.Filter(input.Racer(),gamepad),
                                     gamepad,input.MouseWheelDelta(),dt);
                frame.hudParams.x=photo.hints && capture.empty()?2.f:0.f;
            }
            const bool cut=reset || photo.active!=wasPhoto || previousPresentation!=presentation || (lastPose.witchHeadUp.w>.5f)!=hideHull;
            if(cut) {
                frame.renderParams.x=0;
                if(options.profile) log << std::format("Camera cut on frame {} (nose={}, hangar={})\n",frames,hideHull,presentation);
            }
            previousPresentation=presentation;
            ShipPose(frame,state,cut?nullptr:&lastPose,hideHull);

            frame.hudParams.y=flightTime;
            frame.hudParams.z=gamepad?1.f:0.f;
            if(!race.active) frame.circuitInfo.w=static_cast<float>(pilot.DistrictIndex());
            if(race.active && !race.finished && !photo.active) {
                const auto gate=pilot.Course().at(race.next);
                frame.raceInfo={float(race.next),race.elapsed,race.countdown,race.perfect ? race.flash : -race.flash};
                frame.nextGate={gate.x,gate.y,gate.z,race.missed ? 1.f:0.f};
                const auto count=pilot.Course().size();
                const auto visible=std::min<size_t>(count-race.next,3);
                frame.circuitInfo={float(count),west?1.f:0.f,float(visible),0};
                for(size_t i=0;i<visible;++i) {
                    const auto& p=pilot.Course()[race.next+i];
                    const auto n=pilot.GateNormal(race.next+i);
                    frame.gateOrigins[i]={p.x,p.y,p.z,NeonFlight::GateRadius};
                    frame.gateNormals[i]={n.x,n.y,n.z,0};
                }
                const auto prev=race.next?pilot.Course()[race.next-1]:NeonFlight::Spawn;
                const auto approach=pilot.GateNormal(race.next?race.next-1:0);
                frame.approachOrigin={prev.x,prev.y,prev.z,0};
                frame.approachForward={approach.x,approach.y,approach.z,0};
                // Using the normals from the gate planes keeps a bend stable
                // as the current gate changes. It is independent of pilot yaw.
                const auto bend=[&](size_t before){
                    const auto entry=pilot.GateNormal(before);
                    const auto out=pilot.GateNormal(before+1);
                    return std::atan2(out.x*entry.z-out.z*entry.x,entry.x*out.x+entry.z*out.z);
                };
                if(race.next>0) frame.circuitInfo.w=bend(race.next-1);
                if(race.next+1<count) {
                    frame.splitInfo.z=bend(race.next);
                    frame.splitInfo.w=1;
                }
                if (chaseRecord && race.countdown<=0) {
                    if (const auto delta=pace.Delta()) {
                        frame.splitInfo.x=*delta;
                        frame.splitInfo.y=1;
                    }
                    if (const auto ghost=pace.At(race.elapsed)) {
                        const auto distance=XMVectorGetX(XMVector3Length(XMLoadFloat3(&ghost->position)-XMLoadFloat3(&state.position)));
                        // Never overlap the player when the racing lines meet.
                        if(distance>9 && distance<280) {
                            const auto mat=XMMatrixRotationRollPitchYaw(-ghost->pitch,ghost->yaw,ghost->bank);
                            XMStoreFloat4(&frame.paceRight,mat.r[0]);
                            XMStoreFloat4(&frame.paceForward,mat.r[2]);
                            auto& p=ghost->position;
                            frame.pacePosition={p.x,p.y,p.z,std::clamp((distance-9)/6,0.f,1.f)*std::clamp((280-distance)/65,0.f,1.f)};
                            const bool paceCut=cut || lastPose.pacePosition.w==0 ||
                                XMVectorGetX(XMVector3Length(XMLoadFloat4(&lastPose.pacePosition)-XMLoadFloat4(&frame.pacePosition)))>12;
                            const auto& last=paceCut?frame:lastPose;
                            frame.lastPacePosition=last.pacePosition;
                            frame.lastPaceRight=last.paceRight;
                            frame.lastPaceForward=last.paceForward;
                        }
                    }
                }
            }
            frame.approachForward.w=UnderBridge(frame.witchPos);
            frame.flightAssist={state.altitudeAGL,state.pitch,state.yaw,state.throttle};
            lastPose=frame;
            reset=false;
            float target = 0;
            if (settings.dofMode == DofMode::AlwaysOn) target = 0.85f;
            if (settings.dofMode == DofMode::AutoHover)
                target = 0.80f * (1.0f - world_detail::ramp(35, 55, frame.witchSpeed));
            dofStrength = automated ? (options.dof.value_or(false)?0.85f:0.f)
                                    : std::lerp(dofStrength, target, 1.0f - std::exp(-dt * 8.0f));
            if (frames == 0 || weatherPreview) weather.SetImmediate(settings.weather, frame.sunDir.y, options.rainbow);
            weather.Update(envDt, settings.weather, frame.cameraPos, frame.sunDir.y, elapsed, frame.cameraForward);
            if(!automated) audio.Update(pilot,paused,&weather.State(),elapsed,std::max(0.f,elapsed-paradeStart));
            weather.Apply(frame);
            // Suppress any previous notification while reading the backbuffer.
            // Photo mode always saves a clean frame, including rapid repeats.
            if(capture.empty() && !menu.IsOpen()) frame.approachOrigin.w=screenshotNotice;
            ApplyOptics(frame, settings, dofStrength, world);
            frame.marketInfo.y=std::max(0.f,elapsed-paradeStart);

            UiOverlayFrame overlay;
            if (menu.IsOpen()) {
                menu.Resize(renderer.Width(), renderer.Height());
                overlay = menu.Frame(settings, clock, renderer.DxrEnabled(), renderer.HdrActive(), wallSeconds, automated);
            }
            const auto renderStart = options.profile ? Clock::now() : Clock::time_point{};
            if (!options.stationarySeries.empty() && frames >= 15) {
                if (!stationary) stationary = frame;
                frame = *stationary;
                if (frames >= 64) capture = options.stationarySeries / std::format(L"{:02}.png", frames-64);
            }
            renderer.EndSimulation();
            const bool saved=renderer.Render(frame, capture, overlay);
            if (!saved && (automated || options.switchSmoke)) throw std::runtime_error("PNG export failed");
            if(!automated && !capture.empty()) screenshotNotice=saved?1.55f:-3.0f;
            if (options.profile) cpu.push_back(CpuFrameSample::Finish(start, renderStart, !capture.empty()));
            ++frames;
            if (!options.stationarySeries.empty() && frames == captureFrames)
                fs::copy_file(capture, options.capture, fs::copy_options::overwrite_existing);
            if (!automated && ((options.fgSmokeFrames && frames == options.fgSmokeFrames) ||
                (options.switchSmoke && frames == 48))) break;
            if (automated && frames == captureFrames) {
                log << std::format("Capture rendered {} frames, flight advanced {:.3f} s, time of day {:.5f} h\n",
                                   frames, flightTime, frame.timeOfDay);
                break;
            }
        }
        window.Hide();
        renderer.WaitForGpu();
    } catch (...) {
        window.Hide();
        renderer.ReportValidation();
        throw;
    }
    if (automated || options.profile) {
        log << std::format("UI overlay: {} texture uploads, {} composited frames\n",
                           renderer.UiUploads(), renderer.UiComposites());
        const auto timing = renderer.TakeGpuTiming();
        if (timing.frames != frames) throw std::runtime_error("Incomplete GPU timing");
        if (timing.milliseconds > 0.0) {
            log << std::format("{} timing: {:.3f} GPU ms/frame ({:.1f} GPU FPS) over {} frames\n",
                               automated ? "Capture" : "Interactive", timing.AverageMs(),
                               1000.0 / timing.AverageMs(), timing.frames);
            if (options.profile) {
                LogFrameTiming(log, timing, cpu);
                LogPassTiming(log, timing);
                log << renderer.ReflexLatencySummary() << '\n';
            }
        }
    }
    const UINT64 errors = renderer.ReportValidation();
    if (automated && frames != captureFrames) throw std::runtime_error("Capture closed before the final frame");
    return errors == 0 ? 0 : 1;
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        const auto executable = ExecutableDirectory();
        const auto options = ParseOptions(argc, argv, executable);
        if (options.help) {
            std::cout << "Nightline [--width W] [--height H] [--start-time hours | --hour hours] "
                         "[--home] [--xbox-preview] [--photo angle] [--race] [--west] [--district 0..7] [--steps N] [--drive] [--soak seconds] [--replay-dir dir [--clip60 first-frame]] "
                         "[--debug-layer] [--profile] [--borderless] [--no-vsync] "
                         "[--dof | --no-dof] [--hdr | --no-hdr] [--no-auto-exposure] [--no-ink] [--no-flare] "
                         "[--upscaler off|taau|fsr|dlss] [--upscale-quality native|dlaa|quality|balanced|performance|dynamic] "
                         "[--reflex off|on|boost] [--dlss-fg|--no-dlss-fg] [--fg-smoke-frames N] "
                         "[--switch-smoke] [--stationary-series dir] [--replay-dir dir --clip60 first_frame] [--district 0..7] [--watch-parade] [--motion-blur 0..1] [--vrs|--no-vrs] [--debug-mv] [--no-dxr] [--no-contact-shadows] [--no-ddgi] [--no-cluster-lights] [--no-taa] [--mute] [--show-hud] "
                         "[--show-pause-menu | --show-settings-menu] [--settings-scroll pixels] "
                         "[--demo-restart-banner (capture only)] "
                         "[--weather clear|cloudy|rain|storm|snow] [--rainbow] "
                         "[--no-physical-atmos] [--no-froxel-fog] [--no-cloud-shadows] [--smoke-capture output.png [--smoke-vista aerial|canal|east|canyon|spire|dusk|market|lantern|broadway|weststreet|kitchen|ocean|racer] | --capture-tour dir]\nK toggles depth of field during flight. U cycles weather.\n";
            return 0;
        }
        EngineLog log(executable / L"engine.log");
        log.out << "\nNightline " << Utf8(Timestamp()) << '\n';
        try {
            const int result = Run(options, executable, log.out);
            log.out << "Exit code: " << result << '\n';
            return result;
        } catch (const std::exception& error) {
            log.out << "Fatal: " << error.what() << "\nExit code: 1\n";
            return 1;
        }
    } catch (const std::exception& error) {
        std::cerr << "Nightline: " << error.what() << '\n';
        return 1;
    }
}
