#include "NeonFlight.h"
#include "../world/IslandField.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>

namespace ww {
namespace {
constexpr float Hull = 2.85f;
constexpr float Clearance = 2.15f;
constexpr float Arm = 13.0f;
constexpr float ChaseAngle = .337f;
constexpr float MaxStep = 1.0f / 180.0f;
static_assert(MaxStep*NeonFlight::BoostSpeed < 1.f);

float Approach(float x, float goal, float k, float dt) { return goal + (x - goal) * std::exp(-k * dt); }
float Signed(float x) { return std::clamp(x, -1.0f, 1.0f); }
float Unit(float x) { return std::clamp(x, 0.0f, 1.0f); }
float Ground(XMFLOAT3 p) { return std::max(0.f, SampleWorld({p.x, p.z}).height); }
float Len(FXMVECTOR v) { return XMVectorGetX(XMVector3Length(v)); }
float Dot(FXMVECTOR a, FXMVECTOR b) { return XMVectorGetX(XMVector3Dot(a, b)); }
XMFLOAT3 Store(FXMVECTOR p) {
    XMFLOAT3 out;
    XMStoreFloat3(&out, p);
    return out;
}

XMVECTOR Heading(float yaw, float pitch) {
    return XMVectorSet(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch), 0);
}

bool Near(const XMFLOAT3& p, const XMFLOAT3& low, const XMFLOAT3& high, float r) {
    return p.x >= low.x - r && p.x <= high.x + r &&
           p.z >= low.z - r && p.z <= high.z + r &&
           p.y >= low.y - r && p.y <= high.y + r;
}

// Signed distance and outward contact normal. Inside an OBB, project through
// the nearest face, including the exact-center case where normalization fails.
float Distance(const WorldCollider& shape, FXMVECTOR p, XMVECTOR& normal) {
    const auto a = XMLoadFloat3(&shape.a), b = XMLoadFloat3(&shape.b);
    if (shape.kind == ColliderKind::Capsule) {
        const auto axis = b - a;
        const auto radial = p - a - axis * Unit(Dot(p - a, axis) / std::max(1.e-8f, Dot(axis, axis)));
        const float len = Len(radial);
        normal = len > .00001f ? radial / len : XMVectorSet(1, 0, 0, 0);
        return len - shape.radius;
    }
    const auto q = XMLoadFloat4(&shape.rotation);
    const auto local = XMVector3InverseRotate(p - a, q);
    const auto delta = local - XMVectorClamp(local, -b, b);
    const float len = Len(delta);
    if (len > .00001f) {
        normal = XMVector3Rotate(delta / len, q);
        return len;
    }
    const auto margin = Store(b - XMVectorAbs(local));
    const int axis = margin.x < margin.y ? (margin.x < margin.z ? 0 : 2) : (margin.y < margin.z ? 1 : 2);
    const auto n = XMVectorSetByIndex(XMVectorZero(), std::copysign(1.f, XMVectorGetByIndex(local, axis)), axis);
    normal = XMVector3Rotate(n, q);
    return -std::min({margin.x, margin.y, margin.z});
}
}

void NeonFlight::Configure(std::vector<XMFLOAT3> gates, std::span<const WorldCollider> colliders,
                           std::filesystem::path bestFile) {
    gates_ = std::move(gates);
    normals_.clear();
    routeId_ = 14695981039346656037ULL;
    XMFLOAT3 previous = Spawn;
    for (const auto& gate : gates_) {
        const auto segment = XMLoadFloat3(&gate) - XMLoadFloat3(&previous);
        if (!(Len(segment) > .01f)) throw std::invalid_argument("Degenerate race segment");
        normals_.push_back(Store(XMVector3Normalize(segment)));
        for (float value : {gate.x, gate.y, gate.z})
            routeId_ = (routeId_ ^ std::bit_cast<std::uint32_t>(value)) * 1099511628211ULL;
        previous = gate;
    }

    obstacles_.clear();
    obstacles_.reserve(colliders.size());
    for (auto shape : colliders) {
        const auto a = XMLoadFloat3(&shape.a), b = XMLoadFloat3(&shape.b);
        if (shape.kind == ColliderKind::Capsule) {
            const auto radius = XMVectorReplicate(shape.radius);
            obstacles_.push_back({shape, Store(XMVectorMin(a,b) - radius), Store(XMVectorMax(a,b) + radius)});
        } else {
            const auto input = XMLoadFloat4(&shape.rotation);
            const auto q = XMVectorGetX(XMVector4LengthSq(input)) > 1.e-8f
                         ? XMQuaternionNormalize(input) : XMQuaternionIdentity();
            XMStoreFloat4(&shape.rotation, q);
            const auto rotation = XMMatrixRotationQuaternion(q);
            const auto extent = XMVectorAbs(rotation.r[0]) * shape.b.x + XMVectorAbs(rotation.r[1]) * shape.b.y +
                                XMVectorAbs(rotation.r[2]) * shape.b.z;
            obstacles_.push_back({shape, Store(a - extent), Store(a + extent)});
        }
    }

    bestFile_ = std::move(bestFile);
    race_ = {};
    if (!bestFile_.empty()) {
        std::ifstream file(bestFile_);
        std::uint64_t id = 0;
        float best = 0;
        if (file >> id >> best && id == routeId_ && std::isfinite(best) && best > 0) race_.best = best;
    }
    Start(false);
}

void NeonFlight::Start(bool race) {
    const float best = race_.best;
    race_ = {};
    race_.best = best;
    race_.active = race && !gates_.empty();
    race_.countdown = race_.active ? 3.f : 0.f;
    clock_ = 0;
    phase_ = 0;
    noseView_ = false;
    district_ = Canal;
    Place(Spawn, 0);
}

bool NeonFlight::Visit(size_t district) {
    if(race_.active || race_.finished || district>=Districts.size()) return false;
    district_=district;
    const auto& stop=Districts[district_];
    Place(stop.origin,stop.yaw);
    return true;
}

void NeonFlight::Place(XMFLOAT3 p, float yaw) {
    state_ = {};
    state_.position = p;
    state_.forward = Store(Heading(yaw, 0));
    state_.yaw = cameraYaw_ = yaw;
    state_.altitudeAGL = p.y - Ground(p);
    state_.windEnergy = 1;
    state_.windVelocity = {4, 0, -3};
    state_.speed = 0;
    state_.hovering = true;
    yawRate_ = aimPitch_ = pitchHold_ = chargeDelay_ = crashCooldown_ = 0;
    lookAhead_ = cameraPitch_ = cameraRoll_ = cameraSpeed_ = 0;
    watchingParade_ = district_==Parade && !race_.active;
    paradeBoom_ = watchingParade_ ? 1.f : 0.f;
    cameraDistance_ = Arm + paradeBoom_ * 1.4f;
    paradeSeconds_ = 0;
    paradeFraming_ = watchingParade_ ? .178f : 0.f;
    cameraYaw_ += paradeFraming_;
    exhausted_ = false;
    CameraStep(0);
}

void NeonFlight::Recover() {
    if (race_.finished || race_.countdown > 0) return;
    if (!race_.active) {
        Visit(district_);
        return;
    }
    const auto n = normals_[race_.next];
    const float energy = state_.windEnergy;
    Place(race_.next == 0 ? Spawn : gates_[race_.next - 1], std::atan2(n.x,n.z));
    state_.windEnergy = std::max(.35f, energy);
    race_.penalty += 2.f;
    clock_ += 2.0;
    race_.elapsed = static_cast<float>(clock_);
    race_.missed = false;
    race_.flash = 0;
}

void NeonFlight::Update(const NeonInput& input, float dt) {
    if (dt <= 0 || !std::isfinite(dt) || race_.finished) return;
    if (input.switchView) noseView_ = !noseView_;
    if(watchingParade_) {
        const float stick=std::abs(input.steer)+std::abs(input.pitch)+std::abs(input.strafe)+std::abs(input.lift);
        if(input.throttle>.015f || input.brake>.015f || stick>.018f || input.boost || input.switchView ||
           std::abs(input.mouseX)+std::abs(input.mouseY)>.4f) watchingParade_=false;
        else paradeSeconds_+=dt;
    }
    if (race_.countdown > 0) {
        const float wait = std::min(dt, race_.countdown);
        race_.countdown -= wait;
        dt -= wait;
        if (race_.countdown < .00001f) race_.countdown = 0;
        if (dt <= 0) return;
    }
    // Substep so even an oblique boost path advances < 1m per contact solve.
    // Spread mouse displacement across steps, never multiply it by frame time.
    const int count = std::max(1, static_cast<int>(std::ceil(dt / MaxStep)));
    const float step = dt / static_cast<float>(count);
    NeonInput in = input;
    in.mouseX /= static_cast<float>(count);
    in.mouseY /= static_cast<float>(count);
    for (int i = 0; i < count && !race_.finished; ++i) Step(in, step);
    CameraStep(dt);
}

void NeonFlight::Step(const NeonInput& input, float dt) {
    auto& s = state_;
    const auto previous = s.position;
    const float speed = Unit(s.speed / BoostSpeed);
    const float brake = Unit(input.brake);
    const float strafe = Signed(input.strafe);
    const float lift = Signed(input.lift);

    phase_ = std::fmod(phase_ + dt, 100.f);
    race_.flash = std::max(0.f, race_.flash - dt * 1.25f);
    s.impactRecoil *= std::exp(-5.5f * dt);
    crashCooldown_ = std::max(0.f, crashCooldown_ - dt);
    chargeDelay_ = std::max(0.f, chargeDelay_ - dt);
    if (s.windEnergy > .26f || !input.boost) exhausted_ = false;
    const bool boost = input.boost && !exhausted_ && s.windEnergy > 0 && brake < .15f;
    if (boost) {
        s.windEnergy = std::max(0.f, s.windEnergy - .285f * dt);
        if (s.windEnergy == 0) exhausted_ = true;
        chargeDelay_ = .68f;
    } else if (chargeDelay_ <= 0) {
        s.windEnergy = Unit(s.windEnergy + (.127f + .09f * s.skimFactor) * dt);
    }
    const float power = boost ? 1.f : Unit(input.throttle) * (1.f - brake);
    s.throttle = Approach(s.throttle, power, 12, dt);
    s.boost = Approach(s.boost, boost ? 1.f : 0.f, boost ? 10.f : 6.f, dt);
    s.surge = s.boost;

    // Keep a similar turning radius at maximum boost, without quickening
    // the lower end of the stick while hovering over a narrow waterway.
    const float fast = Unit((s.speed-62.f)/(BoostSpeed-62.f));
    const float turnRate = 2.42f - .67f * speed + .83f * fast;
    const float grip = 10.f + fast * 4.4f;
    const float command = Signed(input.steer) * turnRate + input.mouseX * .0026f / dt;
    yawRate_ = Approach(yawRate_, std::clamp(command, -5.f, 5.f), 15.f, dt);
    s.yaw = std::remainder(s.yaw + yawRate_ * dt, XM_2PI);
    s.turn = Signed(yawRate_ / turnRate);
    const float lean = Signed(s.turn * (.43f + .56f * speed) + .44f * strafe);
    s.bank = Approach(s.bank, -.86f * lean, 8.5f, dt);
    if (std::abs(input.pitch) > .01f || std::abs(input.mouseY) > .05f) {
        aimPitch_ = std::clamp(aimPitch_ + Signed(input.pitch) * 1.25f * dt - input.mouseY * .0021f, -.97f, .97f);
        pitchHold_ = .22f;
    } else {
        pitchHold_ = std::max(0.f, pitchHold_ - dt);
        if (pitchHold_ == 0) aimPitch_ = Approach(aimPitch_, 0, 3.5f, dt);
    }

    const auto heading = Heading(s.yaw, 0);
    const auto right = XMVectorSet(std::cos(s.yaw), 0, -std::sin(s.yaw), 0);
    const auto velocity = XMLoadFloat3(&s.velocity);
    const float current = Dot(velocity, heading);
    const float target = (CruiseSpeed + (BoostSpeed - CruiseSpeed) * s.boost) * s.throttle * std::cos(aimPitch_);
    const float drive = boost ? 3.1f : power > 0 ? 1.55f : .74f;
    const float forward = Approach(current, target, drive + brake * 6.f, dt);
    const float sideways = Approach(Dot(velocity, right), strafe * (26.f+5.f*fast), grip + brake * 5.f, dt);
    float climb = forward * std::tan(aimPitch_) + lift * (32.f+12.f*fast);
    // Altitude trim is only active on a race approach. Manual control wins,
    // and stopping the motors still holds a stationary hover.
    if (race_.active && !race_.missed && std::abs(lift) < .01f && pitchHold_ == 0 && std::abs(aimPitch_) < .065f) {
        const auto delta = XMLoadFloat3(&gates_[race_.next]) - XMLoadFloat3(&previous);
        const float distance = std::max(12.f, Len(XMVectorSetY(delta,0)));
        const float closing = Unit(Dot(delta, heading) / distance) * std::max(0.f, forward);
        climb += std::clamp(XMVectorGetY(delta) * 1.3f * closing / distance, -30.f, 30.f);
    }
    const float vertical = Approach(s.velocity.y, std::clamp(climb, -108.f, 108.f), 9.f+4.f*fast, dt);
    s.pitch = Approach(s.pitch, aimPitch_ + .16f * lift + .04f * s.boost, 11, dt);
    s.forward = Store(Heading(s.yaw, s.pitch));
    // Cap the full velocity vector. Banking and climbing at the same time
    // must not give a shortcut around the 540 km/h limiter.
    const auto desired = XMVector3ClampLength(
        XMVectorSetY(heading * forward + right * sideways, vertical),0.f,BoostSpeed);
    s.velocity = Store(desired);
    s.position = Store(XMLoadFloat3(&previous) + desired * dt);
    ResolveContacts();
    const auto actual = XMLoadFloat3(&s.velocity);
    s.speed = Len(actual);
    s.acceleration = Store((actual - velocity) / dt);
    s.hovering = s.speed < 1;
    s.skimFactor = Unit(1.f - s.altitudeAGL / 15.f) * Unit((s.speed - 10.f) / 35.f);
    if (race_.active) RaceStep(previous, dt);
}

void NeonFlight::ResolveContacts() {
    auto& s = state_;
    auto velocity = XMLoadFloat3(&s.velocity);
    auto p = XMLoadFloat3(&s.position);
    float impact = 0;
    const auto slide = [&](FXMVECTOR normal, float penetration) {
        p += normal * (penetration + .003f);
        const float closing = -Dot(velocity, normal);
        if (closing <= 0) return;
        if (closing > impact) {
            impact = closing;
            s.impactNormal = Store(normal);
        }
        velocity += normal * (closing * (closing > 12.f ? 1.18f : 1.f));
    };
    // Repeat after a correction to catch a second face in alley corners.
    for (int pass = 0; pass < 3; ++pass) {
        bool touched = false;
        for (const auto& item : obstacles_) {
            if (!Near(Store(p), item.low, item.high, Hull)) continue;
            XMVECTOR normal;
            const float distance = Distance(item.shape, p, normal);
            if (distance >= Hull) continue;
            slide(normal, Hull - distance);
            touched = true;
        }
        if (!touched) break;
    }
    const float ground = Ground(Store(p));
    const float floor = ground + Clearance;
    if (XMVectorGetY(p) < floor) slide(XMVectorSet(0, 1, 0, 0), floor - XMVectorGetY(p));
    constexpr float ceiling = 680.f;
    if (XMVectorGetY(p) > ceiling) slide(XMVectorSet(0, -1, 0, 0), XMVectorGetY(p) - ceiling);
    // Keep long free-flight sessions within the modeled ocean.
    constexpr float limit = 2400.f;
    const auto flat = XMVectorSetY(p, 0);
    if (Len(flat) > limit) slide(-XMVector3Normalize(flat), Len(flat) - limit);

    s.position = Store(p);
    s.velocity = Store(velocity);
    s.altitudeAGL = s.position.y - ground;
    if (impact > 7.f && crashCooldown_ <= 0) {
        s.impactRecoil = Unit(impact / 48.f);
        s.throttle *= 1.f - .8f * s.impactRecoil;
        s.boost = 0;
        crashCooldown_ = .27f;
    }
}

void NeonFlight::RaceStep(XMFLOAT3 previous, float dt) {
    const auto gate = XMLoadFloat3(&gates_[race_.next]);
    const auto normal = XMLoadFloat3(&normals_[race_.next]);
    const auto before = XMLoadFloat3(&previous) - gate;
    const auto after = XMLoadFloat3(&state_.position) - gate;
    const float from = Dot(before, normal), to = Dot(after, normal);
    // Intersect the swept path with the hoop plane in the correct direction.
    // Approaching the target from the wrong side never awards a checkpoint.
    race_.missed = to > 0;
    if (from <= 0 && to >= 0 && to > from) {
        const float crossing = -from / (to - from);
        const float error = Len(XMVectorLerp(before, after, crossing));
        if (error <= GateRadius) {
            race_.flash = 1;
            race_.perfect = error <= GateRadius * .4f;
            race_.perfectCount += race_.perfect ? 1u : 0u;
            race_.missed = false;
            state_.windEnergy = Unit(state_.windEnergy + (race_.perfect ? .3f : .13f));
            if (++race_.next == gates_.size()) {
                clock_ += dt * crossing;
                race_.elapsed = static_cast<float>(clock_);
                race_.finished = true;
                RecordBest();
                return;
            }
        }
    }
    clock_ += dt;
    race_.elapsed = static_cast<float>(clock_);
}

void NeonFlight::RecordBest() {
    if (race_.best > 0 && race_.elapsed >= race_.best) return;
    race_.best = race_.elapsed;
    race_.newBest = true;
    if (bestFile_.empty()) return;
    const std::filesystem::path temp = bestFile_.wstring() + std::format(L".{}.tmp", GetCurrentProcessId());
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << routeId_ << ' ' << std::setprecision(9) << race_.best << '\n';
    out.close();
    if (out.fail() || !MoveFileExW(temp.c_str(), bestFile_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        race_.saveFailed = true;
    }
}

void NeonFlight::CameraStep(float dt) {
    const auto& s = state_;
    // Orbit the boom towards a bend over the last second of the approach.
    // Continue looking at the same gate across the timing plane. This is a
    // camera offset only: steering, collision and gate tests stay independent.
    float lead=0;
    if (race_.active && !race_.finished && !race_.missed && s.speed>12) {
        const auto aim=[&](const XMFLOAT3& p) {
            const float angle=std::atan2(p.x-s.position.x,p.z-s.position.z);
            return std::remainder(angle-s.yaw,XM_2PI);
        };
        const auto& now=gates_[race_.next];
        const float dist=std::hypot(now.x-s.position.x,now.z-s.position.z);
        const float mix=Unit((s.speed*1.66f-dist)/std::max(48.f,s.speed*1.32f));
        const float current=aim(now);
        float target=std::abs(current)<1.46f ? current : 0;
        // Bearing is ill-conditioned very close to the gate centre.
        if(dist<30) target*=dist/30;
        if(race_.next+1<gates_.size()) {
            const float exit=aim(gates_[race_.next+1]);
            if(std::abs(exit)<1.60f)
                target=std::lerp(target,exit,mix*mix*(3-2*mix));
        }
        lead=std::clamp(target*.39f,-.32f,.32f)*Unit((s.speed-12)/33);
    }
    lookAhead_=Approach(lookAhead_,lead,6.8f,dt);
    // Follow each passing group from a fixed hover. Hands on the controls
    // release the pan without taking over the pilot's heading or throttle.
    if(watchingParade_) {
        const float cycle=std::fmod(paradeSeconds_,534.454f/10.5f);
        auto curve=[&](float a,float b) {
            float u=Unit((cycle-a)/(b-a));
            return u*u*(3-2*u);
        };
        // Lead the fish and pass the framing to the drum, then to the fox.
        paradeFraming_=.178f+1.295f*curve(1.18f,8.13f)-.299f*curve(8.13f,10.5f)
            +.207f*(curve(4.9f,8.6f)-curve(8.6f,11.37f))
            +.296f*curve(10.5f,13.57f)-.27f*curve(13.57f,15.8f)
            +.60f*curve(15.8f,19.23f)-1.622f*curve(19.23f,28.1f);
    } else paradeFraming_=Approach(paradeFraming_,0,5.21f,dt);
    paradeBoom_=Approach(paradeBoom_,watchingParade_?1.f:0.f,4.4f,dt);
    const float aim=s.yaw+lookAhead_+paradeFraming_;
    cameraYaw_ = aim + Approach(std::remainder(cameraYaw_ - aim, XM_2PI), 0, 14, dt);
    cameraPitch_ = Approach(cameraPitch_, s.pitch * .88f, 14, dt);
    cameraRoll_ = Approach(cameraRoll_, s.bank * .13f, 6, dt);
    cameraSpeed_ = Approach(cameraSpeed_, Unit(s.speed / BoostSpeed), 5, dt);

    // Shorten the boom immediately on occlusion, then spring it back. Distance
    // steps also test the spaces between the hull and the desired eye.
    const float allowed = BoomLimit(-Heading(cameraYaw_, cameraPitch_ - ChaseAngle - .105f*paradeBoom_),Arm + paradeBoom_*1.4f + cameraSpeed_ * .68f);
    cameraDistance_ = std::min(allowed, Approach(cameraDistance_, allowed, 7.5f, dt));
}

float NeonFlight::BoomLimit(FXMVECTOR back,float requested) const {
    const auto& s=state_;
    const auto p=XMLoadFloat3(&s.position);
    float allowed=requested;
    constexpr float margin = .60f;
    for (const auto& obstacle : obstacles_) {
        if (!Near(s.position, obstacle.low, obstacle.high, allowed + margin)) continue;
        float travel = 0;
        for (int i = 0; i < 24 && travel < allowed; ++i) {
            XMVECTOR n;
            const float safe = Distance(obstacle.shape, p + back * travel, n) - margin;
            if (safe < .015f || Dot(n,back) >= 0) {
                if (safe < .015f) allowed = travel;
                break;
            }
            travel += safe;
        }
    }
    const float down = -XMVectorGetY(back);
    if (down > .01f) allowed = std::min(allowed, (s.altitudeAGL - margin) / down);
    return std::max(.2f,allowed);
}

void NeonFlight::Apply(FrameConstants& frame, unsigned width, unsigned height, bool hud) const {
    const auto& s = state_;
    const bool nose = NoseView();
    const float aspect = static_cast<float>(std::max(1u, width)) / static_cast<float>(std::max(1u, height));
    const auto origin = XMLoadFloat3(&s.position);
    const auto eye = nose ? origin + XMVectorSet(0, .85f, 0, 0)
                           : origin - Heading(cameraYaw_, cameraPitch_ - ChaseAngle - .105f*paradeBoom_) * cameraDistance_;
    const float shake = s.impactRecoil * .018f + s.boost * .0017f;
    const float yaw = nose ? s.yaw : cameraYaw_;
    const float pitch = nose ? s.pitch - .035f : cameraPitch_ - .139f;
    const auto forward = Heading(yaw + std::sin(phase_ * 53) * shake, pitch + std::cos(phase_ * 72) * shake);
    const auto up = XMVector3Rotate(XMVectorSet(0, 1, 0, 0),
                                    XMQuaternionRotationNormal(forward, nose ? s.bank * .36f : cameraRoll_));
    const auto view = XMMatrixLookToLH(eye, forward, up);
    const auto basis = XMMatrixTranspose(view);
    const float fov = XMConvertToRadians((nose ? 67.f : 55.f + 4.f*paradeBoom_) + cameraSpeed_ * 8.f + s.boost * 5.f);
    const auto projection = MakeReverseZPerspectiveFovLH(fov, aspect);
    const auto viewProj = view * projection;
    XMStoreFloat4x4(&frame.viewProj, viewProj);
    XMStoreFloat4x4(&frame.invViewProj, XMMatrixInverse(nullptr, viewProj));
    XMStoreFloat4x4(&frame.view, view);
    XMStoreFloat4x4(&frame.proj, projection);
    frame.cameraPos = Store(eye);
    frame.cameraForward = Store(forward);
    frame.cameraRight = Store(basis.r[0]);
    frame.cameraUp = Store(basis.r[1]);
    frame.aspect = aspect;
    frame.fovY = fov;
    frame.screenSize = {static_cast<float>(std::max(1u, width)), static_cast<float>(std::max(1u, height))};
    frame.invScreenSize = {1.f / frame.screenSize.x, 1.f / frame.screenSize.y};
    frame.hudParams.x = hud ? 1.f : 0.f;
    frame.witchPos = s.position;
    frame.witchForward = s.forward;
    frame.witchVel = s.velocity;
    frame.witchSpeed = s.speed;
    frame.witchAltitudeAGL = s.altitudeAGL;
    frame.witchSkimFactor = s.skimFactor;
    frame.windEnergy = s.windEnergy;
}
}
