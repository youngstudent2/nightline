#pragma once

#include "../src/gameplay/PhotoInput.h"
#include <iostream>
#include <stdexcept>

inline void TestPhotoInput() {
    using namespace ww;
    const auto check = [](bool ok, const char* what) {
        if (!ok) throw std::runtime_error(what);
    };
    PhotoInput photo;
    NeonInput keys{.throttle=1, .steer=-1, .mouseX=13, .mouseY=-4};
    photo.Begin(keys, false);
    auto c = photo.Filter(keys, false);
    check(!c.throttle && !c.steer && !c.mouseX && !c.mouseY, "Photo camera inherited flight input");
    keys.pitch = 1;
    c = photo.Filter(keys, false);
    check(!c.throttle && !c.steer && c.pitch == 1 && c.mouseX == 13 && c.mouseY == -4,
          "Photo camera swallowed independent input");
    keys.steer = 1;
    keys.brake = 1;
    c = photo.Filter(keys, false);
    check(c.steer == 1 && !c.throttle && c.brake == 1, "Photo camera reversal without a neutral frame");
    keys.throttle = keys.brake = 0;
    keys.steer = -1;
    c = photo.Filter(keys, false);
    check(c.steer == -1 && !c.throttle, "Photo axis relocked after reversal");
    keys.throttle = 1;
    check(photo.Filter(keys, false).throttle == 1, "Photo zoom did not unlock on release");

    NeonInput pad{.throttle=.88f, .brake=.4f, .steer=.25f, .strafe=-.6f, .lift=.73f};
    photo.Begin(pad, true);
    for (int i=0; i<60; ++i) {
        pad.throttle = i % 2 ? .68f : .54f;
        c = photo.Filter(pad, true);
        check(!c.throttle && !c.brake && !c.steer && !c.strafe && !c.lift,
              "Photo camera drifted with held pad input");
    }
    pad.brake = pad.strafe = 0;
    pad.steer = -.25f;
    c = photo.Filter(pad, true);
    check(c.steer == -.25f && !c.lift && !c.throttle, "Photo pad axes failed to unlock independently");
    pad.brake = .6f;
    pad.strafe = -.55f;
    c = photo.Filter(pad, true);
    check(c.brake == .6f && c.strafe == -.55f && !c.lift && !c.throttle, "Photo pad re-engagement");
    check(photo.Filter(keys, false).throttle == 1, "Photo mouse/keyboard takeover");
    check(photo.Filter(pad, true).lift == .73f, "Photo pad takeover");
    photo.Begin({}, false);
    check(photo.Filter(keys, false).mouseX == 13, "Photo suppressed a new mouse sample");
    std::cout << "Nightline photo input transitions passed.\n";
}
