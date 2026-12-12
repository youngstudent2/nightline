#pragma once

#include "FlightState.h"
#include "../world/CityWorld.h"
#include <array>
#include <filesystem>
#include <span>
#include <vector>

namespace ww {
// All axes are normalized except mouse deltas in pixels. Positive pitch aims up.
struct NeonInput {
    float throttle = 0, brake = 0, steer = 0, pitch = 0, strafe = 0, lift = 0;
    float mouseX = 0, mouseY = 0;
    bool boost = false, switchView = false;
};

struct NeonRace {
    bool active = false, finished = false, newBest = false, saveFailed = false, traceSaveFailed = false;
    bool perfect = false, missed = false;
    float countdown = 0, elapsed = 0, best = 0, penalty = 0, flash = 0;
    size_t next = 0, perfectCount = 0;
};

class NeonFlight {
public:
    static constexpr float GateRadius = 18.0f;
    static constexpr XMFLOAT3 Spawn{0, 75, -390};
    static constexpr float CruiseSpeed = 82.0f, BoostSpeed = 150.0f;

    void Configure(std::vector<XMFLOAT3> gates, std::span<const WorldCollider> colliders,
                   std::filesystem::path bestFile = {});
    void Start(bool race);
    // A district is an excursion waypoint only. Race resets always use gates.
    struct District { XMFLOAT3 origin; float yaw; const wchar_t* name; };
    static constexpr size_t Canal = 5, Parade = 6, Meridian = 7;
    static constexpr std::array<District,8> Districts{{
        {{-136.5f,9.7f,-386}, 0, L"鱼市夜街"},
        {{331,9.1f,-300}, -XM_PIDIV2, L"环港商业街"},
        {{-773.5f,10,-382}, 0, L"西岸食集"},
        {{591.5f,12,-373}, 0, L"东港车站"},
        {{-423,362,-702}, .55f, L"云顶天际线"},
        {Spawn, 0, L"中央运河"},
        {{0,120,-414}, 0, L"霓虹夜祭"},
        {{-6,39.5f,1244}, XM_PI+.012f, L"北辰灯市"}
    }};
    bool Visit(size_t district);
    [[nodiscard]] size_t DistrictIndex() const { return district_; }
    [[nodiscard]] size_t NextDistrict() const {
        return district_==0 ? Parade : district_==Parade ? Meridian : district_==Meridian ? 1 : (district_+1)%(Canal+1);
    }
    void Recover();
    void Update(const NeonInput& input, float dt);
    void Apply(FrameConstants& frame, unsigned width, unsigned height, bool hud) const;

    [[nodiscard]] const FlightState& State() const { return state_; }
    [[nodiscard]] const std::vector<XMFLOAT3>& Course() const { return gates_; }
    [[nodiscard]] XMFLOAT3 GateNormal(size_t index) const { return normals_.at(index); }
    [[nodiscard]] const NeonRace& Race() const { return race_; }
    [[nodiscard]] float BoomLimit(FXMVECTOR back,float requested) const;
    [[nodiscard]] float CameraYaw() const { return NoseView()?state_.yaw:cameraYaw_; }
    [[nodiscard]] bool NoseView() const { return noseView_ || cameraDistance_ < 4.8f; }

private:
    struct Obstacle {
        WorldCollider shape;
        XMFLOAT3 low, high;
    };
    std::vector<Obstacle> obstacles_;
    std::vector<XMFLOAT3> gates_, normals_;
    std::filesystem::path bestFile_;
    std::uint64_t routeId_ = 0;
    FlightState state_;
    NeonRace race_;
    float yawRate_ = 0, aimPitch_ = 0, pitchHold_ = 0, chargeDelay_ = 0;
    bool watchingParade_ = false;
    float paradeSeconds_ = 0, paradeFraming_ = 0, paradeBoom_ = 0;
    float cameraYaw_ = 0, cameraPitch_ = 0, cameraDistance_ = 13, cameraRoll_ = 0;
    float lookAhead_ = 0;
    float phase_ = 0, cameraSpeed_ = 0, crashCooldown_ = 0;
    size_t district_ = Canal;
    bool noseView_ = false, exhausted_ = false;
    double clock_ = 0;

    void Place(XMFLOAT3 position, float yaw);
    void Step(const NeonInput& input, float dt);
    void ResolveContacts();
    void RaceStep(XMFLOAT3 previous, float dt);
    void CameraStep(float dt);
    void RecordBest();
};
}
