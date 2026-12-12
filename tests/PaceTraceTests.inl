#pragma once
#include "../src/gameplay/PaceTrace.h"
#include "../src/world/Airspace.h"
#include <iterator>
#include <limits>

inline void TestPaceTrace() {
    using namespace ww;
    namespace fs = std::filesystem;
    const auto check = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(std::string("Pace trace: ") + message);
    };
    struct TempLap {
        fs::path record, ghost;
        ~TempLap() {
            std::error_code ec;
            fs::remove(ghost, ec);
            fs::remove(record, ec);
        }
    };
    const auto stem = std::format("nightline-{}-{}", GetCurrentProcessId(), GetTickCount64());
    TempLap files{fs::temp_directory_path() / (stem + ".best"), fs::temp_directory_path() / (stem + ".ghost")};

    NeonFlight pilot;
    PaceTrace trace;
    const auto start = [&] {
        pilot.Start(true);
        trace.Start(pilot);
        pilot.Update({}, 3.f);
        trace.Update(pilot);
        check(!trace.Delta(), "countdown clears previous split");
    };
    const auto tick = [&](NeonInput input, float dt = .05f) {
        pilot.Update(input, dt);
        trace.Update(pilot);
    };
    const auto fly = [&](bool boost, float dt = .05f) {
        for (int i = 0; i < 5000 && !pilot.Race().finished; ++i) {
            const auto& s = pilot.State();
            const auto gate = pilot.Course().at(pilot.Race().next);
            const float aim = std::atan2(gate.x - s.position.x, gate.z - s.position.z);
            const float steer = std::clamp(3.f * std::remainder(aim - s.yaw, XM_2PI), -1.f, 1.f);
            tick({.throttle=1, .steer=steer, .boost=boost}, dt);
        }
        check(pilot.Race().finished && pilot.Race().next == CanalCircuit.size(), "complete course");
    };
    pilot.Configure(CanalCircuit, {}, files.record);
    trace.Configure(pilot, files.ghost);
    start();
    check(!trace.At(0) && !trace.Delta() && trace.Best() == 0, "first attempt has no ghost");

    // Exercise the atan2 seam while hovering. Then recover partway through
    // an off-axis move; the recorded position must never lerp through the gap.
    float seam = -1;
    for (int i = 0; i < 36; ++i) {
        const float yaw = pilot.State().yaw;
        tick({.steer=1});
        if (yaw > 3.f && pilot.State().yaw < 0) seam = pilot.Race().elapsed - .025f;
    }
    check(seam > 0, "crossed yaw seam");
    for (int i = 0; i < 20; ++i) tick({.throttle=1});
    const float before = pilot.Race().elapsed;
    const auto previous = pilot.State().position;
    pilot.Recover();
    trace.Update(pilot);
    const float after = pilot.Race().elapsed;
    fly(false);
    const float slow = pilot.Race().elapsed;
    check(trace.Best() == slow && !trace.SaveFailed() && !trace.Delta(), "first PB captured");
    check(trace.At(seam) && trace.At(seam)->forward.z < -.99f, "short yaw interpolation");
    check(trace.At(before) && trace.At(before)->position.x == previous.x &&
          !trace.At(before + 1) && trace.At(after) && trace.At(after)->position.z == NeonFlight::Spawn.z,
          "recovery teleport has a hole in playback");
    check(trace.At(0) && trace.At(slow) && !trace.At(-.1f) && !trace.At(slow + .1f) &&
          !trace.At(std::numeric_limits<float>::quiet_NaN()), "playback range");
    check(fs::file_size(files.ghost) < 48000, "compact lap");

    pilot.Configure(CanalCircuit, {}, files.record);
    trace.Configure(pilot, files.ghost);
    check(trace.Best() == slow && !trace.At(before + 1) && trace.At(seam) &&
          trace.At(seam)->forward.z < -.99f, "round trip");
    start();
    for (int i = 0; i < 20; ++i) tick({.throttle=1, .boost=true});
    const float mark = pilot.Race().elapsed;
    const float z0 = pilot.State().position.z;
    tick({.throttle=1, .boost=true});
    const float z1 = pilot.State().position.z;
    while (!pilot.Race().next && pilot.Race().elapsed < 4) tick({.throttle=1, .boost=true});
    check(pilot.Race().next == 1 && trace.Delta() && *trace.Delta() < -2.f, "faster checkpoint split");
    fly(true);
    const float fast = pilot.Race().elapsed;
    check(trace.Best() == fast && !trace.SaveFailed() && fast < slow && trace.Delta() &&
          std::abs(*trace.Delta() - (fast - slow)) < .001f, "new PB vs prior PB");
    const auto mid = trace.At(mark + .025f);
    check(mid && std::abs(mid->position.z - (z0 + z1) * .5f) < .001f && mid->boost > .98f, "interpolated pose");
    trace.Configure(pilot, files.ghost);
    check(trace.Best() == fast, "replacement persisted");
    start();
    fly(false, 1.f / 60.f);
    check(trace.Best() == fast && trace.Delta() && *trace.Delta() > 0, "slower lap keeps PB");

    std::ifstream in(files.ghost, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    in.close();
    const auto reject = [&](const std::string& bad) {
        std::ofstream(files.ghost, std::ios::binary | std::ios::trunc).write(bad.data(), bad.size());
        trace.Configure(pilot, files.ghost);
        check(trace.Best() == 0 && !trace.At(0), "malformed or stale file accepted");
    };
    check(bytes.size() > 100, "saved best data available");
    reject(bytes.substr(0, 15));
    reject(bytes.substr(0, bytes.size() - 1));
    reject(bytes + "!");
    for (size_t offset : {size_t(0), size_t(4), size_t(8), size_t(20), size_t(24), size_t(32), bytes.size() - 1}) {
        auto bad = bytes;
        bad[offset] ^= 0x40;
        reject(bad);
    }

    // A failed disk write must still leave a viable PB for this session.
    pilot.Configure(CanalCircuit, {});
    trace.Configure(pilot, files.record / L"no-directory.ghost");
    start();
    fly(true);
    check(trace.SaveFailed() && trace.At(1) && trace.Best() == pilot.Race().best, "failed save fallback");
    pilot.Configure(CanalCircuit, {});
    trace.Configure(pilot);
    start();
    fly(true, 1.f / 60.f);
    check(!trace.SaveFailed() && trace.At(1) && trace.Best() > 0, "memory only");
}
