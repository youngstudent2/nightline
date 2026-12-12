#pragma once

#include "../src/gameplay/NeonFlight.h"
#include "../src/world/WestCircuit.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

inline void TestWestCircuit(std::span<const ww::WorldCollider> city) {
    using namespace ww;
    const auto check = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(std::string("West circuit: ") + message);
    };
    check(!city.empty() && !WestCircuit.empty(), "missing city or gates");
    const auto last = WestCircuit.back();
    check(last.x == NeonFlight::Spawn.x && last.y == NeonFlight::Spawn.y && last.z == NeonFlight::Spawn.z,
          "finish should return to the start");

    // A centered run alone won't catch a sign cutting through the outer rim.
    // Keep the entire hoop, its 2.7 m frame, and a little headroom clear.
    constexpr float envelope = NeonFlight::GateRadius + 4.f;
    for (const auto& gate : WestCircuit) {
        check(gate.y > envelope, "submerged hoop");
        const auto point = XMLoadFloat3(&gate);
        for (const auto& collider : city) {
            const auto a = XMLoadFloat3(&collider.a);
            const auto b = XMLoadFloat3(&collider.b);
            if (collider.kind == ColliderKind::Capsule) {
                const auto axis = b - a;
                const float t = XMVectorGetX(XMVector3Dot(point - a, axis)) /
                                std::max(1.e-8f, XMVectorGetX(XMVector3LengthSq(axis)));
                const auto delta = point - a - axis * std::clamp(t, 0.f, 1.f);
                check(XMVectorGetX(XMVector3Length(delta)) > envelope + collider.radius, "gate clips a pillar");
            } else {
                const auto local = XMVector3InverseRotate(point - a, XMLoadFloat4(&collider.rotation));
                const auto delta = local - XMVectorClamp(local, -b, b);
                check(XMVectorGetX(XMVector3LengthSq(delta)) > envelope * envelope, "gate clips a building");
            }
        }
    }

    NeonFlight pilot, openSky;
    pilot.Configure(WestCircuit, city);
    openSky.Configure(WestCircuit, {});
    for (bool boost : {false, true}) {
        float reference = 0;
        // Include the 30 Hz endurance mode and both ends of the playtest range.
        for (int rate : {20, 30, 60, 144}) {
            const float dt = 1.f / static_cast<float>(rate);
            pilot.Start(true);
            openSky.Start(true);
            float peak = 0;
            for (int i = 0; i < rate * 155 && !pilot.Race().finished; ++i) {
                const auto& s = pilot.State();
                const auto gate = pilot.Course().at(pilot.Race().next);
                const float heading = std::atan2(gate.x - s.position.x, gate.z - s.position.z);
                const float steer = std::clamp(3.f * std::remainder(heading - s.yaw, XM_2PI), -1.f, 1.f);
                const NeonInput input{.throttle=1, .steer=steer, .boost=boost};
                pilot.Update(input, dt);
                openSky.Update(input, dt);
                peak=std::max(peak,pilot.State().speed);
                check(pilot.State().speed <= NeonFlight::BoostSpeed+.001f, "overspeed during descent");
                check(!pilot.Race().missed && !pilot.NoseView(), "missed gate or camera obstruction");
                check(pilot.State().impactRecoil == 0.f, "route collision");
                // Even a slow wall slide can deflect the trajectory without
                // triggering recoil. Compare the same inputs without buildings.
                const auto p = XMLoadFloat3(&pilot.State().position);
                const auto free = XMLoadFloat3(&openSky.State().position);
                check(XMVectorGetX(XMVector3LengthSq(p - free)) < .0001f, "wall contact on the racing line");
            }
            const auto& race = pilot.Race();
            check(race.finished && race.perfectCount == WestCircuit.size() && race.penalty == 0, "incomplete lap");
            check(peak >= (boost ? NeonFlight::BoostSpeed : NeonFlight::CruiseSpeed)-.5f, "circuit peak speed");
            if (!reference) reference = race.elapsed;
            check(std::abs(reference - race.elapsed) < .35f, "frame-dependent lap time");
            std::cout << std::format("West circuit | {} Hz | {} | {} gates | {:.3f} s | peak {:.2f} km/h\n",
                                     rate, boost ? "boost" : "cruise", race.next, race.elapsed,peak*3.6f);
        }
    }
}
