#pragma once
#include "../src/gameplay/NeonFlight.h"
#include "../src/world/Airspace.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

inline void TestNeonFlight(std::span<const ww::WorldCollider> city) {
    using namespace ww;
    const auto check = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(std::string("Neon flight: ") + message);
    };
    const auto path = std::filesystem::temp_directory_path() /
        std::format("neon-lap-{}-{}.dat", GetCurrentProcessId(), GetTickCount64());
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); }
    } cleanup{path};

    NeonFlight visit;
    visit.Configure({{0,75,-260}},city);
    for(size_t i=0;i<NeonFlight::Districts.size();++i) {
        check(visit.Visit(i),"district jump");
        const auto origin=visit.State().position;
        for(int tick=0;tick<480;++tick) {
            visit.Update({.throttle=.372f},1.f/60);
            if (visit.State().impactRecoil>.01f || visit.NoseView()) {
                std::cerr<<"District "<<i<<" at "<<tick<<" near "<<visit.State().position.x<<", "<<visit.State().position.z<<"\n";
                check(false,"district approach must stay clear");
            }
        }
        visit.Recover();
        const auto pos=visit.State().position;
        check(origin.x==pos.x && origin.y==pos.y && origin.z==pos.z,"recover in current district");
    }
    check(visit.Visit(0) && visit.NextDistrict()==NeonFlight::Parade,"parade follows market");
    check(visit.Visit(NeonFlight::Meridian) && visit.NextDistrict()==1,"leave the northern promenade");
    check(visit.Visit(NeonFlight::Parade) && visit.NextDistrict()==NeonFlight::Meridian,"leave parade on next district");
    for(int tick=0;tick<570;++tick) visit.Update({},1.f/60);
    check(visit.CameraYaw()>1.12f && std::abs(visit.State().yaw)<.001f,"idle festival camera independent of pilot");
    for(int tick=0;tick<80;++tick) visit.Update({.throttle=.22f},1.f/60);
    check(std::abs(visit.CameraYaw())<.016f && visit.State().speed>0,"pilot takes back parade camera");
    visit.Recover();
    check(visit.CameraYaw()>.1f && visit.CameraYaw()<.23f,"reset returns to lead float");
    visit.Start(true);
    check(!visit.Visit(0) && !visit.Visit(42),"reject jump during time trial");
    NeonFlight pilot;
    const std::vector<XMFLOAT3> gates{{0,75,-260},{0,64,-90},{0,82,95}};
    pilot.Configure(gates, {}, path);
    check(!pilot.Race().active && pilot.State().hovering && pilot.State().speed == 0, "free flight hover");

    FrameConstants frame{};
    pilot.Apply(frame, 1920, 1080, true);
    const auto ndc = XMVector3TransformCoord(XMLoadFloat3(&pilot.State().position), XMLoadFloat4x4(&frame.viewProj));
    const float screenY = .5f - .5f * XMVectorGetY(ndc);
    check(std::abs(XMVectorGetX(ndc)) < .001f && screenY > .65f && screenY < .72f, "chase framing");
    pilot.Update({.switchView=true}, .016f);
    check(pilot.NoseView(), "nose camera toggle");
    for (int rate : {30, 144}) {
        pilot.Start(false);
        const float dt = 1.f / static_cast<float>(rate);
        for (int i = 0; i < rate; ++i) pilot.Update({.mouseX=200 * dt, .mouseY=-80 * dt}, dt);
        check(pilot.State().pitch > .13f && pilot.State().yaw > .42f, "mouse pilot axes");
        pilot.Update({}, 1.f);
        check(std::abs(pilot.State().yaw - .52f) < .002f && std::abs(pilot.State().pitch) < .02f,
              "mouse displacement independent of frame rate and pitch recovery");
    }
    pilot.Start(true);
    const NeonInput thrust{.throttle=1};
    pilot.Update(thrust, 2.95f);
    check(pilot.Race().countdown > 0 && pilot.State().speed == 0 && pilot.Race().elapsed == 0, "countdown hold");
    pilot.Update(thrust, .10f);
    check(std::abs(pilot.Race().elapsed - .05f) < .001f, "countdown remainder");
    pilot.Update(thrust, 10.f);
    const auto first = pilot.Race();
    check(first.next == 3 && first.finished && first.perfectCount == 3, "forward gate crossings and trim");
    const float coastTime=(gates.back().z-NeonFlight::Spawn.z)/NeonFlight::CruiseSpeed;
    check(first.newBest && first.elapsed > coastTime+.45f && first.elapsed < coastTime+.95f &&
          !first.saveFailed && first.penalty==0, "interpolated finish");
    pilot.Update(thrust, .5f);
    check(pilot.Race().elapsed == first.elapsed, "finished time frozen");

    pilot.Configure(gates, {}, path);
    check(pilot.Race().best == first.best, "course best persisted");
    pilot.Start(true);
    pilot.Update({.throttle=1, .strafe=1}, 6.f);
    check(pilot.Race().missed && pilot.Race().next == 0, "off-axis pass rejected");
    pilot.Recover();
    check(!pilot.Race().missed && pilot.Race().penalty == 2 && pilot.State().position.z == NeonFlight::Spawn.z,
          "early recovery at spawn");
    pilot.Update(thrust, 3.f);
    check(pilot.Race().next == 1, "gate after recovery");
    pilot.Recover();
    check(pilot.State().position.z == gates[0].z && pilot.Race().penalty == 4, "checkpoint recovery");
    pilot.Update(thrust, 9.f);
    check(pilot.Race().finished && !pilot.Race().newBest && pilot.Race().best == first.best, "slower lap preserves record");

    pilot.Configure({{0,75,-259}}, {}, path);
    check(pilot.Race().best == 0, "route fingerprint");
    pilot.Update({.boost=true}, 2.f);
    check(pilot.State().speed > NeonFlight::BoostSpeed*.98f && pilot.State().windEnergy < .44f,
          "boost impulse and depletion");
    pilot.Update({.brake=1}, 1.5f);
    check(pilot.State().speed < .1f && pilot.State().windEnergy > .50f, "airbrakes and capacitor");
    pilot.Update({.steer=1, .lift=1}, .34f);
    check(pilot.State().yaw > 0 && pilot.State().bank < 0 && pilot.State().position.y > 80, "right bank and climb");
    pilot.Update({.lift=-1}, 4.f);
    check(pilot.State().altitudeAGL > 2.f, "water clearance");
    pilot.Start(false);
    pilot.Update({.boost=true}, 4.f);
    check(pilot.State().windEnergy < .001f && pilot.State().boost < .1f, "empty capacitor disengages boost");

    // Verify physical speed, distance travelled, and the speed sent to the HUD
    // independently. A display-only clamp would still let diagonals move too fast.
    check(NeonFlight::CruiseSpeed == 82.f && NeonFlight::BoostSpeed == 150.f, "updated speed limits");
    const NeonInput sprint{.throttle=1, .boost=true};
    float referenceDistance = 0;
    for (int rate : {20, 30, 60, 144}) {
        const float dt = 1.f / static_cast<float>(rate);
        pilot.Start(false);
        for (int i = 0; i < 6*rate; ++i) pilot.Update({.throttle=.5f},dt);
        check(std::abs(pilot.State().speed-.5f*NeonFlight::CruiseSpeed) < .1f, "half trigger cruise speed");
        for (int i = 0; i < 6*rate; ++i) pilot.Update(thrust,dt);
        check(std::abs(pilot.State().speed-NeonFlight::CruiseSpeed) < .1f, "full trigger cruise speed");
        pilot.Start(false);
        for (int i = 0; i < 3*rate; ++i) pilot.Update(sprint,dt);
        pilot.Apply(frame,1920,1080,true);
        check(std::abs(pilot.State().velocity.z-NeonFlight::BoostSpeed) < .1f &&
              std::abs(frame.witchSpeed*3.6f-540.f) < .36f, "540 km/h at full boost");
        const float distance = pilot.State().position.z-NeonFlight::Spawn.z;
        if (!referenceDistance) referenceDistance = distance;
        check(std::abs(distance-referenceDistance) < .65f, "frame-dependent boost distance");
        const float startBrake = pilot.State().position.z;
        pilot.Update({.throttle=1,.brake=1,.boost=true},1.5f);
        check(pilot.State().speed < .1f && pilot.State().position.z-startBrake < 34.f &&
              pilot.State().boost < .001f, "brake overrides throttle and boost");
        pilot.Start(false);
        for (int i = 0; i < 3*rate; ++i) {
            const auto before = XMLoadFloat3(&pilot.State().position);
            pilot.Update({.throttle=1,.strafe=1,.lift=1,.boost=true},dt);
            const auto& state = pilot.State();
            const float actual = XMVectorGetX(XMVector3Length(XMLoadFloat3(&state.velocity)));
            const float travel = XMVectorGetX(XMVector3Length(XMLoadFloat3(&state.position)-before));
            check(actual <= NeonFlight::BoostSpeed+.001f && std::abs(state.speed-actual) < .001f &&
                  travel < dt*NeonFlight::BoostSpeed+.001f, "diagonal velocity limiter");
        }
        check(pilot.State().velocity.x > 10.f && pilot.State().velocity.y > 10.f &&
              pilot.State().speed > NeonFlight::BoostSpeed-.1f, "diagonal boost still steers and climbs");
        pilot.Recover();
        check(pilot.State().hovering && pilot.State().speed == 0 && pilot.State().windEnergy == 1 &&
              pilot.State().position.z == NeonFlight::Spawn.z, "free flight reset from top speed");
        std::cout << std::format("Sprint | {} Hz | {:.2f} km/h | {:.2f} m in 3 s\n",
                                 rate, frame.witchSpeed*3.6f, distance);
    }

    // At 20 Hz a single render frame covers several checkpoints. Use an
    // unimpeded second pilot as a reference for the exact finish-plane time.
    std::vector<XMFLOAT3> closeGates;
    for (int i=0; i<16; ++i) closeGates.push_back({0,75,NeonFlight::Spawn.z+320.f+2.f*i});
    NeonFlight uninterrupted;
    uninterrupted.Configure({},{});
    pilot.Configure(closeGates,{});
    pilot.Start(true);
    pilot.Update({},3.f);
    bool crossedSeveral = false;
    for (int i=0; i<80 && !pilot.Race().finished; ++i) {
        const auto previousGate = pilot.Race().next;
        const float from = uninterrupted.State().position.z;
        uninterrupted.Update(sprint,.05f);
        pilot.Update(sprint,.05f);
        crossedSeveral |= pilot.Race().next > previousGate+1;
        if (pilot.Race().finished) {
            const float to = uninterrupted.State().position.z;
            const float t = (closeGates.back().z-from)/(to-from);
            check(t >= 0 && t <= 1 && std::abs(pilot.Race().elapsed-(i+t)*.05f) < .001f,
                  "boost finish interpolated within the render frame");
        }
    }
    check(crossedSeveral && pilot.Race().finished && pilot.Race().perfectCount == closeGates.size() &&
          pilot.Race().penalty == 0 && pilot.State().speed > NeonFlight::BoostSpeed-.2f,
          "swept crossing of closely spaced gates at top speed");

    const WorldCollider wall{ColliderKind::Box, {0,75,-265}, {60,70,.05f}};
    WorldCollider pillar{ColliderKind::Capsule, {0,0,-265}, {0,140,-265}};
    pillar.radius = .2f;
    for (const auto obstacle : {wall, pillar}) {
        pilot.Configure({}, std::span(&obstacle,1));
        float recoil = 0;
        for (int i = 0; i < 48; ++i) {
            pilot.Update({.boost=true}, .05f);
            recoil = std::max(recoil, pilot.State().impactRecoil);
            check(pilot.State().position.z < -267.7f, "thin obstacle tunneling");
        }
        check(recoil > .65f, "collision feedback");
    }
    // Relocate the same thin obstacles beyond the acceleration run-up.
    for (auto obstacle : {wall,pillar}) {
        obstacle.a.z = NeonFlight::Spawn.z+360.f;
        if (obstacle.kind==ColliderKind::Capsule) obstacle.b.z = obstacle.a.z;
        pilot.Configure({},std::span(&obstacle,1));
        float peak = 0, recoil = 0;
        for(int i=0;i<72;++i) {
            pilot.Update(sprint,.05f);
            peak=std::max(peak,pilot.State().speed);
            recoil=std::max(recoil,pilot.State().impactRecoil);
            check(pilot.State().position.z < obstacle.a.z-2.7f,"tunneling at top speed");
        }
        check(peak > NeonFlight::BoostSpeed-.2f && recoil > .65f, "full speed collision");
    }
    auto angled = wall;
    XMStoreFloat4(&angled.rotation, XMQuaternionRotationRollPitchYaw(0, XM_PIDIV4, 0));
    pilot.Configure({}, std::span(&angled,1));
    for (int i = 0; i < 40; ++i) pilot.Update({.boost=true}, .05f);
    check(pilot.State().position.x < -8.f && pilot.State().position.z > angled.a.z, "glancing slide along OBB");
    const WorldCollider rearWall{ColliderKind::Box, {0,75,-398}, {40,40,.1f}};
    pilot.Configure({}, std::span(&rearWall,1));
    pilot.Apply(frame, 1280, 720, false);
    check(frame.cameraPos.z > -398 && frame.cameraPos.z < -394, "camera boom occlusion");

    check(pilot.BoomLimit(XMVectorSet(0,0,-1,0),30) < 8.f &&
          pilot.BoomLimit(XMVectorSet(0,0,1,0),30)==30.f, "orbit camera blocked only against the rear wall");
    check(pilot.BoomLimit(XMVectorSet(0,-1,0,0),120) < pilot.State().altitudeAGL, "orbit camera above water");

    // Fly the actual loop with the same analog steer/throttle inputs as a
    // controller. No pose injection, skipping gates or checkpoint resets.
    check(!city.empty() && !CanalCircuit.empty(), "missing procedural city or course");
    pilot.Configure(CanalCircuit, city);
    NeonFlight openSky;
    openSky.Configure(CanalCircuit,{});
    for (bool boost : {false, true}) {
        float reference = 0;
        for (int rate : {20, 30, 60, 144}) {
            pilot.Start(true);
            openSky.Start(true);
            float peak = 0;
            for (int i = 0; i < rate * 90 && !pilot.Race().finished; ++i) {
                const auto& s = pilot.State();
                const auto gate = pilot.Course().at(pilot.Race().next);
                const float aim = std::atan2(gate.x - s.position.x, gate.z - s.position.z);
                const float steer = std::clamp(3.f * std::remainder(aim - s.yaw, XM_2PI), -1.f, 1.f);
                const NeonInput control{.throttle=1, .steer=steer, .boost=boost};
                pilot.Update(control, 1.f / static_cast<float>(rate));
                openSky.Update(control, 1.f / static_cast<float>(rate));
                peak=std::max(peak,pilot.State().speed);
                const auto separation=XMLoadFloat3(&pilot.State().position)-XMLoadFloat3(&openSky.State().position);
                check(XMVectorGetX(XMVector3LengthSq(separation)) < .0001f, "wall contact on the racing line");
                check(!pilot.Race().missed && !pilot.NoseView(), "missed or occluded gate on circuit");
                check(pilot.State().impactRecoil == 0.f, "unexpected circuit collision");
            }
            check(pilot.Race().finished && pilot.Race().perfectCount == CanalCircuit.size() &&
                  pilot.Race().penalty == 0.f, "incomplete circuit");
            check(peak <= NeonFlight::BoostSpeed+.001f &&
                  peak >= (boost ? NeonFlight::BoostSpeed : NeonFlight::CruiseSpeed)-.5f, "circuit peak speed");
            if (reference == 0.f) reference = pilot.Race().elapsed;
            check(std::abs(reference - pilot.Race().elapsed) < .18f, "frame-dependent circuit time");
            std::cout << std::format("Canal circuit | {} Hz | {} | {} gates | {:.3f} s | peak {:.2f} km/h\n",
                                     rate, boost ? "boost" : "cruise", pilot.Race().next, pilot.Race().elapsed,peak*3.6f);
        }
    }
}

inline void TestNeonFlight() { TestNeonFlight(ww::CityWorld().Colliders()); }
