#pragma once

#include "NeonFlight.h"

namespace ww {
// An axis already in use at the instant of a camera cut belongs to flight
// until it returns to neutral or reverses. Other axes are usable immediately.
class PhotoInput {
public:
    void Begin(const NeonInput& held, bool pad) {
        held_ = held;
        pad_ = pad;
        entering_ = true;
    }

    [[nodiscard]] NeonInput Filter(const NeonInput& live, bool pad) {
        if (pad_ != pad) {
            held_ = {};
            pad_ = pad;
            entering_ = false;
        }
        NeonInput out = live;
        out.throttle = Axis(live.throttle, held_.throttle);
        out.brake = Axis(live.brake, held_.brake);
        out.steer = Axis(live.steer, held_.steer);
        out.pitch = Axis(live.pitch, held_.pitch);
        out.strafe = Axis(live.strafe, held_.strafe);
        out.lift = Axis(live.lift, held_.lift);
        // Begin and the first Filter normally read the same raw mouse packet.
        // A repeated delta on a subsequent frame is genuine motion.
        if (entering_ && live.mouseX == held_.mouseX && live.mouseY == held_.mouseY)
            out.mouseX = out.mouseY = 0;
        entering_ = false;
        return out;
    }

private:
    static float Axis(float value, float& blocked) {
        // Input::Racer already maps the stick/trigger dead zones to zero.
        if (value * blocked > 0) return 0;
        blocked = 0;
        return value;
    }

    NeonInput held_{};
    bool pad_ = false, entering_ = false;
};
}
