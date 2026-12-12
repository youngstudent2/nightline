#pragma once
#include "NeonFlight.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <optional>
#include <type_traits>
#include <utility>

namespace ww {
// One immutable personal-best lap, plus the lap currently being flown.
// All times use the same race clock as the HUD, including recovery penalties.
class PaceTrace {
public:
    // Call after NeonFlight::Configure. No file path means memory only.
    void Configure(const NeonFlight& pilot, std::filesystem::path path = {}) {
        *this = PaceTrace{};
        file_ = std::move(path);
        route_ = 14695981039346656037ULL;
        for (const auto& gate : pilot.Course())
            for (float v : {gate.x, gate.y, gate.z})
                route_ = (route_ ^ std::bit_cast<std::uint32_t>(v)) * 1099511628211ULL;
        if (!file_.empty() && pilot.Race().best > 0) Load(pilot.Course().size(), pilot.Race().best);
    }

    // Call immediately after each NeonFlight::Start.
    void Start(const NeonFlight& pilot) {
        lap_.frames.clear();
        lap_.splits.clear();
        delta_.reset();
        previous_ = pilot.State().position;
        previousTime_ = penalty_ = 0;
        saveFailed_ = false;
        recording_ = pilot.Race().active && pilot.Race().elapsed == 0;
        if (recording_) lap_.frames.push_back(Pack(pilot.State(), 0, false));
    }

    // Call once per simulation frame, including the one that crosses the finish.
    void Update(const NeonFlight& pilot) {
        const auto& race = pilot.Race();
        if (!recording_ || !race.active || race.countdown > 0 || race.elapsed <= previousTime_) return;
        const auto& state = pilot.State();
        const bool cut = race.penalty != penalty_;
        const bool crossed = race.next > lap_.splits.size();
        if (crossed) {
            // Non-final gates advance during a physics substep. Interpolate
            // their plane crossing so splits do not jump by a full frame.
            float split = race.elapsed;
            if (!race.finished && !cut) {
                const size_t i = race.next - 1;
                const auto n = pilot.GateNormal(i);
                const auto gate = XMLoadFloat3(&pilot.Course()[i]);
                const auto distance = [&](const XMFLOAT3& p) {
                    return XMVectorGetX(XMVector3Dot(XMLoadFloat3(&p) - gate, XMLoadFloat3(&n)));
                };
                const float a = distance(previous_), b = distance(state.position);
                if (a < 0 && b >= 0) split = std::lerp(previousTime_, race.elapsed, -a / (b - a));
            }
            lap_.splits.push_back(split);
            if (!best_.splits.empty()) delta_ = split - best_.splits.at(race.next - 1);
        }

        const auto& last = lap_.frames.back();
        if (lap_.frames.size() < MaxFrames && (crossed || cut || race.elapsed - last.t >= 1.f / 30.f - .0001f)) {
            auto sample = Pack(state, race.elapsed, cut);
            if (Jump(last, sample)) sample.cut = 1;
            lap_.frames.push_back(sample);
        }
        previous_ = state.position;
        previousTime_ = race.elapsed;
        penalty_ = race.penalty;
        if (!race.finished) return;
        recording_ = false;
        if (!race.newBest) return;
        // A skipped frame spanning several gates or an unusually long session
        // cannot yield a complete trace. Never pair a new time with an old lap.
        if (lap_.splits.size() != pilot.Course().size() || lap_.frames.back().t != race.best) {
            best_ = {};
            saveFailed_ = true;
            return;
        }
        std::swap(best_, lap_);
        saveFailed_ = race.saveFailed || (!file_.empty() && !Save());
    }

    [[nodiscard]] float Best() const { return best_.splits.empty() ? 0 : best_.splits.back(); }
    [[nodiscard]] bool SaveFailed() const { return saveFailed_; }
    // Elapsed minus previous PB at the most recently passed gate. Negative is ahead.
    [[nodiscard]] std::optional<float> Delta() const { return delta_; }

    [[nodiscard]] std::optional<FlightState> At(float t) const {
        if (!std::isfinite(t) || t < 0 || t > Best() || best_.frames.empty()) return {};
        const auto& frames = best_.frames;
        const auto it = std::lower_bound(frames.begin(), frames.end(), t,
            [](const Sample& s, float time) { return s.t < time; });
        if (it == frames.end()) return {};
        // Hide the ghost during a recovery, then reappear at the checkpoint.
        if (it->cut && t < it->t) return {};
        const Sample& b = *it;
        const Sample& a = it == frames.begin() || b.cut ? b : *(it - 1);
        const float dt = b.t - a.t;
        const float u = dt > 0 ? (t - a.t) / dt : 0;
        const auto angle = [u](std::int16_t from, std::int16_t to) {
            // Take the short arc across the +/-pi yaw seam.
            return (from * Radians) + u * std::remainder((to - from) * Radians, XM_2PI);
        };
        FlightState pose{};
        pose.yaw = angle(a.yaw, b.yaw);
        pose.pitch = angle(a.pitch, b.pitch);
        pose.bank = angle(a.bank, b.bank);
        pose.boost = std::lerp(float(a.boost), float(b.boost), u) / 255.f;
        pose.forward = {std::sin(pose.yaw) * std::cos(pose.pitch), std::sin(pose.pitch),
                        std::cos(pose.yaw) * std::cos(pose.pitch)};
        const auto p = XMLoadFloat3(&a.position), q = XMLoadFloat3(&b.position);
        XMStoreFloat3(&pose.position, XMVectorLerp(p, q, u));
        // A substep may finish a few microseconds after a stored pose.
        if (dt >= .0001f) XMStoreFloat3(&pose.velocity, (q - p) / dt);
        pose.speed = XMVectorGetX(XMVector3Length(XMLoadFloat3(&pose.velocity)));
        pose.hovering = pose.speed < 1.f;
        return pose;
    }

private:
    // Native little-endian, fixed-width layout. Keep full precision for time
    // and position. Quantize orientation to 0.006 degrees and thrust to 8 bits.
    static constexpr float Radians = XM_PI / 32767.f;
    static constexpr std::uint32_t Magic = 0x48474C4E, Version = 1, MaxFrames = 65536;
    struct Sample {
        float t;
        XMFLOAT3 position;
        std::int16_t yaw, pitch, bank;
        std::uint8_t boost, cut;
    };
    struct Header {
        std::uint32_t magic, version;
        std::uint64_t route;
        std::uint32_t gates, count;
        float best;
        std::uint32_t checksum;
    };
    static_assert(sizeof(Sample) == 24 && std::is_trivially_copyable_v<Sample>);
    static_assert(sizeof(Header) == 32 && std::endian::native == std::endian::little);
    struct Lap {
        std::vector<Sample> frames;
        std::vector<float> splits;
        std::uint32_t Checksum() const {
            std::uint32_t hash = 2166136261u;
            const auto mix = [&](const auto& values) {
                for (auto b : std::as_bytes(std::span(values)))
                    hash = (hash ^ std::to_integer<std::uint8_t>(b)) * 16777619u;
            };
            mix(splits);
            mix(frames);
            return hash;
        }
    } lap_, best_;
    std::filesystem::path file_;
    std::uint64_t route_ = 0;
    XMFLOAT3 previous_{};
    float previousTime_ = 0, penalty_ = 0;
    bool recording_ = false, saveFailed_ = false;
    std::optional<float> delta_;

    static Sample Pack(const FlightState& s, float t, bool cut) {
        const auto angle = [](float v) { return static_cast<std::int16_t>(std::lround(v / Radians)); };
        return {t, s.position, angle(s.yaw), angle(s.pitch), angle(s.bank),
            static_cast<std::uint8_t>(std::lround(std::clamp(s.boost, 0.f, 1.f) * 255.f)), std::uint8_t(cut)};
    }
    static bool Jump(const Sample& a, const Sample& b) {
        const auto movement = XMLoadFloat3(&a.position) - XMLoadFloat3(&b.position);
        const float dt = b.t - a.t;
        return dt > .2f || XMVectorGetX(XMVector3Length(movement)) > 180.f * dt + .25f;
    }

    void Load(size_t gates, float best) {
        std::ifstream in(file_, std::ios::binary);
        Header h{};
        if (!in.read(reinterpret_cast<char*>(&h), sizeof(h)) || h.magic != Magic || h.version != Version ||
            h.route != route_ || h.gates != gates || !gates || h.count < 2 || h.count > MaxFrames ||
            h.best != best || !std::isfinite(h.best)) return;

        Lap lap;
        lap.splits.resize(gates);
        lap.frames.resize(h.count);
        if (!in.read(reinterpret_cast<char*>(lap.splits.data()), gates * sizeof(float)) ||
            !in.read(reinterpret_cast<char*>(lap.frames.data()), h.count * sizeof(Sample)) ||
            in.peek() != std::char_traits<char>::eof() || lap.Checksum() != h.checksum ||
            lap.splits.back() != best || lap.frames.back().t != best || lap.frames.front().t != 0 ||
            lap.frames.front().cut) return;
        float last = 0;
        for (float t : lap.splits) {
            if (!(t > last && t <= best)) return;
            last = t;
        }
        const Sample* prior = nullptr;
        for (const auto& frame : lap.frames) {
            const auto& p = frame.position;
            if (!(std::abs(p.x) <= 2401 && std::abs(p.z) <= 2401 && p.y >= 0 && p.y <= 681) ||
                frame.cut > 1 || (prior && (!(frame.t > prior->t) || (!frame.cut && Jump(*prior, frame))))) return;
            prior = &frame;
        }
        best_ = std::move(lap);
    }

    bool Save() const {
        const auto temp = file_.wstring() + std::format(L".{}.tmp", GetCurrentProcessId());
        const Header h{Magic, Version, route_, static_cast<std::uint32_t>(best_.splits.size()),
            static_cast<std::uint32_t>(best_.frames.size()), Best(), best_.Checksum()};
        std::ofstream out(std::filesystem::path(temp), std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(&h), sizeof(h));
        out.write(reinterpret_cast<const char*>(best_.splits.data()), best_.splits.size() * sizeof(float));
        out.write(reinterpret_cast<const char*>(best_.frames.data()), best_.frames.size() * sizeof(Sample));
        out.close();
        if (!out.fail() && MoveFileExW(temp.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        DeleteFileW(temp.c_str());
        return false;
    }
};
}
