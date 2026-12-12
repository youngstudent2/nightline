#pragma once

#include "../src/core/Input.h"
#include "../src/gameplay/NeonFlight.h"
#ifndef NIGHTLINE_CONTROL_REVIEW_STANDALONE
#include "../src/ui/InGameMenu.h"
#endif
#include <iostream>
#include <stdexcept>
#include <string>

// Resolve the two XInput symbols inside the test executable. No physical
// controller is queried or vibrated. Do not include this in the game target.
namespace control_review {
inline XINPUT_STATE device{};
inline bool connected = false;
inline DWORD slot = 0;
inline XINPUT_VIBRATION motors{};
inline void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(std::string("Input: ") + what);
}
}

extern "C" DWORD WINAPI XInputGetState(DWORD index, XINPUT_STATE* state) WIN_NOEXCEPT {
    if (index != control_review::slot || !control_review::connected) return ERROR_DEVICE_NOT_CONNECTED;
    *state = control_review::device;
    return ERROR_SUCCESS;
}
extern "C" DWORD WINAPI XInputSetState(DWORD index, XINPUT_VIBRATION* output) WIN_NOEXCEPT {
    if (index != control_review::slot || !control_review::connected) return ERROR_DEVICE_NOT_CONNECTED;
    control_review::motors = *output;
    return ERROR_SUCCESS;
}

#ifndef NIGHTLINE_CONTROL_REVIEW_STANDALONE
// Run in the full test executable. The small standalone probe only links
// Input.cpp and deliberately omits the UI and flight implementation.
inline void TestXboxMenu() {
    using namespace control_review;
    using Screen = ww::InGameMenu::Screen;
    using Action = ww::InGameMenu::Action;
    slot = 0;
    connected = true;
    device = {};
    motors = {};
    ww::GameSettings settings;
    ww::TimeOfDay clock(22.5f);
    ww::InGameMenu menu(settings);
    menu.Resize(1920, 1080);
    menu.Courses(false, 34, 0, 0);
    menu.Show(Screen::Home);
    ww::Input input;
    input.HandleMessage(nullptr, WM_SETFOCUS, 0, 0);
    input.SetUiMode(true);
    auto& pad = device.Gamepad;
    constexpr float dt = 1.f/60;
    auto frame = [&](WORD buttons = 0, SHORT x = 0, SHORT y = 0) {
        pad.wButtons = buttons;
        pad.sThumbLX = x;
        pad.sThumbLY = y;
        input.BeginFrame();
        input.PollGamepads();
        menu.SetGamepad(input.usingGamepad);
        const bool open = menu.IsOpen();
        if (input.GamepadJustPressed(XINPUT_GAMEPAD_START)) menu.Back();
        else if (open) check(!menu.Update(input, settings, clock, dt), "unexpected Xbox menu exit");
        if (open != menu.IsOpen()) input.SetUiMode(menu.IsOpen());
    };
    auto tap = [&](WORD button) { frame(button); frame(); };
    auto expect = [&](Action wanted) {
        check(menu.ConsumeAction() == wanted && menu.ConsumeAction() == Action::None,
              "Xbox menu action or duplicate activation");
    };

    frame();
    check(input.GamepadConnected() && input.usingGamepad && menu.InHangar(), "connected pad on home");
    frame(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    frame(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    check(menu.West(), "holding RB must switch routes once");
    frame();
    tap(XINPUT_GAMEPAD_LEFT_SHOULDER);
    check(!menu.West(), "LB returns to canal");
    frame(0, 32767);
    check(menu.West() && input.GamepadJustPressed(XINPUT_GAMEPAD_DPAD_RIGHT), "stick route selection");
    frame(0, 18000);
    check(input.GamepadHeld(XINPUT_GAMEPAD_DPAD_RIGHT) && !input.GamepadJustPressed(XINPUT_GAMEPAD_DPAD_RIGHT),
          "menu hysteresis lost its direction");
    frame();
    frame(0, 18000);
    check(!input.GamepadHeld(XINPUT_GAMEPAD_DPAD_RIGHT) && menu.West(), "sub-threshold stick selected a route");
    frame();

    // One deliberate direction per movement. A physical D-pad command wins
    // when a player rests the stick in a conflicting direction.
    frame(XINPUT_GAMEPAD_DPAD_DOWN, 0, 32767);
    check(!input.GamepadHeld(XINPUT_GAMEPAD_DPAD_UP) && input.GamepadHeld(XINPUT_GAMEPAD_DPAD_DOWN),
          "physical D-pad priority");
    frame();
    frame(0, 0, -32767);
    frame();
    tap(XINPUT_GAMEPAD_DPAD_DOWN); // Pass the festival departure.
    frame(XINPUT_GAMEPAD_A);
    frame(XINPUT_GAMEPAD_A);
    check(menu.InHangar() && settings.autoExposure, "held A accidentally adjusted first setting");
    frame();
    tap(XINPUT_GAMEPAD_A);
    check(!settings.autoExposure, "Xbox toggle");
    frame(0, 0, -32767);
    frame();
    frame(0, -32767);
    frame();
    check(!settings.contactShadows, "Xbox horizontal settings adjustment");
    // From Contact Shadows wrap above Exposure, Defaults and Back.
    for (int i=0; i<4; ++i) tap(XINPUT_GAMEPAD_DPAD_UP);
    tap(XINPUT_GAMEPAD_A);
    check(!settings.controllerRumble, "controller vibration option unreachable");
    tap(XINPUT_GAMEPAD_B);
    check(menu.InHangar() && menu.West(), "B returns from settings");
    tap(XINPUT_GAMEPAD_DPAD_UP);
    tap(XINPUT_GAMEPAD_DPAD_UP);
    frame(0, 0, 32767);
    frame();
    expect(Action::None);
    frame(XINPUT_GAMEPAD_A);
    expect(Action::Race);
    frame(XINPUT_GAMEPAD_A);
    check(!menu.IsOpen() && !input.Racer().boost, "held A launched boost when confirming the race");
    frame();
    frame(XINPUT_GAMEPAD_A);
    check(input.Racer().boost, "A did not re-arm");
    frame();

    ww::NeonFlight pilot;
    pilot.Configure({{0, 75, 0}}, {});
    pilot.Start(true);
    for (int i=0; i<184; ++i) pilot.Update({},dt);
    frame(XINPUT_GAMEPAD_X);
    check(input.GamepadJustPressed(XINPUT_GAMEPAD_X), "X recovery edge");
    pilot.Recover();
    frame(XINPUT_GAMEPAD_X);
    check(pilot.Race().penalty == 2 && !input.GamepadJustPressed(XINPUT_GAMEPAD_X), "X repeats recovery");
    frame();
    frame(XINPUT_GAMEPAD_START);
    frame(XINPUT_GAMEPAD_START);
    check(menu.IsOpen() && !menu.InHangar(), "Menu button did not pause once");
    frame();
    frame(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    frame(XINPUT_GAMEPAD_RIGHT_SHOULDER | XINPUT_GAMEPAD_B);
    frame(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    check(!menu.IsOpen() && !input.Racer().boost, "RB carried from pause into flight");
    frame();
    frame(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    check(input.Racer().boost, "RB did not re-arm");
    frame();
    tap(XINPUT_GAMEPAD_START);
    tap(XINPUT_GAMEPAD_DPAD_DOWN);
    tap(XINPUT_GAMEPAD_A);
    expect(Action::Race);
    check(menu.West() && !menu.IsOpen(), "Xbox pause restart changed course");

    menu.Show(Screen::Results);
    input.SetUiMode(true);
    tap(XINPUT_GAMEPAD_LEFT_SHOULDER);
    check(!menu.West(), "results route selector");
    tap(XINPUT_GAMEPAD_A);
    expect(Action::Race);
    menu.Show(Screen::Results);
    input.SetUiMode(true);
    tap(XINPUT_GAMEPAD_B);
    expect(Action::Home);
    check(menu.InHangar(), "Xbox results back to home");
    tap(XINPUT_GAMEPAD_DPAD_DOWN);
    tap(XINPUT_GAMEPAD_A);
    expect(Action::Explore);
    check(!menu.IsOpen(), "Xbox free flight");
    std::cout << "Nightline Xbox-only menu, course selection, settings, recovery and retry passed.\n";
}
#endif

// Passing a null window keeps this test in memory. Input sees the same
// device transitions without capturing, clipping or hiding a system cursor.
inline void TestPadCursor() {
    using namespace control_review;
    slot=0;
    connected=true;
    device={};
    auto& pad=device.Gamepad;
    ww::Input input;
    input.HandleMessage(nullptr,WM_SETFOCUS,0,0);
    input.SetUiMode(true);
    auto move=[&](int x,int y) {
        input.HandleMessage(nullptr,WM_MOUSEMOVE,0,MAKELPARAM(x,y));
    };
    auto tick=[&](WORD buttons=0) {
        input.BeginFrame();
        pad.wButtons=buttons;
        input.PollGamepads();
    };
    move(180,210);
    tick();
    check(input.HideClientCursor() && !input.MouseCaptured() && input.MousePos().x==-1,
          "controller menu must hide and clear hover without capturing");
    move(180,210);
    move(181,211);
    move(179,208);
    check(input.usingGamepad && input.HideClientCursor() && input.MousePos().x==-1,
          "stationary pointer or minor jitter released controller");
    move(190,209);
    input.PollGamepads();
    check(!input.HideClientCursor() && input.MousePos().x==190 && input.MousePos().y==209,
          "deliberate movement restores menu cursor and hover");
    tick(XINPUT_GAMEPAD_DPAD_DOWN);
    input.SetUiMode(false);
    tick();
    pad.bRightTrigger=255;
    tick();
    check(input.Racer().throttle>.99f && input.HideClientCursor(),"pad flight cursor");
    move(197,209);
    input.PollGamepads();
    check(!input.HideClientCursor() && !input.usingGamepad,"flight mouse movement did not restore cursor");
    pad.bRightTrigger=0;
    tick();
    check(!input.HideClientCursor(),"returning a trigger to neutral hid a mouse pointer");
    tick(XINPUT_GAMEPAD_BACK);
    input.ReleaseMouse(nullptr);
    input.SetUiMode(false);
    check(input.HideClientCursor(),"entering photo mode restored an arrow");
    input.BeginFrame();
    input.HandleMessage(nullptr,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(197,209));
    input.PollGamepads();
    check(!input.HideClientCursor() && input.MouseWheelDelta()==WHEEL_DELTA,"photo wheel handoff");
    tick(XINPUT_GAMEPAD_START);
    input.SetUiMode(true);
    check(input.HideClientCursor(),"opening pause restored an arrow");
    input.BeginFrame();
    input.HandleMessage(nullptr,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(240,270));
    pad.sThumbLX=32767;
    input.PollGamepads();
    check(input.MouseLeftPressed() && !input.HideClientCursor(),"controller swallowed menu click");
    input.BeginFrame();
    pad.sThumbLX=-32767;
    input.PollGamepads();
    check(input.MouseLeftDown() && !input.HideClientCursor(),"controller interrupted slider drag");
    input.HandleMessage(nullptr,WM_LBUTTONUP,0,MAKELPARAM(270,270));
    pad={};
    tick();
    input.SetUiMode(false);
    input.HandleMessage(nullptr,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(270,270));
    check(input.MouseCaptured() && input.HideClientCursor(),"manual lock cursor");
    tick(XINPUT_GAMEPAD_Y);
    check(input.usingGamepad && !input.MouseCaptured() && input.HideClientCursor(),
          "pad must release manual lock and keep cursor hidden");
    input.HandleMessage(nullptr,WM_KILLFOCUS,0,0);
    check(!input.HideClientCursor(),"focus loss must restore arrow");
    input.HandleMessage(nullptr,WM_SETFOCUS,0,0);
    check(input.HideClientCursor(),"focus regain with pad");
    input.BeginFrame();
    input.HandleMessage(nullptr,WM_KEYDOWN,VK_ESCAPE,0);
    input.PollGamepads();
    check(!input.HideClientCursor(),"keyboard pause should restore arrow");
    input.HandleMessage(nullptr,WM_KEYUP,VK_ESCAPE,0);
    tick(XINPUT_GAMEPAD_A);
    check(input.HideClientCursor(),"controller takeover after keyboard pause");
    connected=false;
    tick();
    check(input.GamepadLost() && !input.HideClientCursor(),"disconnected controller left hidden arrow");
    std::cout << "Nightline gamepad cursor, mouse handoff, focus and disconnect passed.\n";
}

inline void TestControlReview() {
    TestPadCursor();
    using namespace control_review;
    slot = 0;
    connected = true;
    device = {};
    motors = {};
    ww::Input input;
    input.HandleMessage(nullptr, WM_SETFOCUS, 0, 0);
    auto& pad = device.Gamepad;
    const auto sample = [&] {
        input.PollGamepads();
        return input.Racer();
    };
    const auto tick = [&] {
        input.BeginFrame();
        return sample();
    };
    pad.sThumbLX = 1600;
    check(!tick().steer && !input.usingGamepad, "resting stick took keyboard focus");
    pad.bRightTrigger = 255;
    pad.wButtons = XINPUT_GAMEPAD_Y | XINPUT_GAMEPAD_A;
    const auto first = tick();
    check(first.throttle > .999f && first.switchView && first.boost, "initial pad action");
    const auto held = tick();
    check(!held.switchView && held.boost, "pad edge versus held button");
    pad.sThumbLX = 32767;
    pad.sThumbRY = -32767;
    pad.bLeftTrigger = 125;
    pad.bRightTrigger = 0;
    pad.wButtons = XINPUT_GAMEPAD_RIGHT_SHOULDER;
    const auto turn = tick();
    check(turn.boost && !turn.throttle && turn.brake > .4f && turn.brake < .55f &&
          turn.steer > .999f && turn.lift < -.999f && !input.GamepadHeld(XINPUT_GAMEPAD_DPAD_RIGHT),
          "RB, analog brake and both sticks in flight");
    pad = {};
    pad.bRightTrigger = 255;
    tick();
    input.SetRumble(.6f, .35f);
    check(motors.wLeftMotorSpeed > motors.wRightMotorSpeed && motors.wRightMotorSpeed > 0, "pad vibration");
    // Match the game's order: BeginFrame -> dispatch keyboard -> poll -> Racer.
    // Function keys should leave the already-held, unchanging throttle intact.
    for (UINT key : {UINT(VK_F12),UINT(VK_F11),UINT('H'),UINT('K'),UINT('P'),UINT('U'),UINT('G')}) {
        input.BeginFrame();
        input.HandleMessage(nullptr, WM_KEYDOWN, key, 0);
        input.HandleMessage(nullptr, WM_KEYUP, key, 0);
        const auto flight = sample();
        check(input.JustPressed(key), "missing shortcut edge");
        if (flight.throttle < .999f || tick().throttle < .999f)
            throw std::runtime_error("Input: shortcut " + std::to_string(key) + " interrupted held RT");
    }

    input.BeginFrame();
    input.HandleMessage(nullptr, WM_KEYDOWN, 'A', 0);
    const auto steer = sample();
    check(steer.steer == -1 && !input.usingGamepad, "deliberate keyboard steering");
    input.SetRumble(1,1);
    check(!motors.wLeftMotorSpeed && !motors.wRightMotorSpeed, "keyboard takeover left rumble enabled");
    input.HandleMessage(nullptr, WM_KEYUP, 'A', 0);
    pad.sThumbRX = 32767;
    check(tick().strafe > .999f && input.usingGamepad, "return to controller");
    input.SetUiMode(true);
    pad.wButtons = XINPUT_GAMEPAD_A;
    const auto menu = tick();
    check(input.GamepadJustPressed(XINPUT_GAMEPAD_A) && !menu.boost && !menu.strafe && !menu.throttle,
          "gameplay leaked through menu");
    input.SetUiMode(false);
    check(!tick().boost, "held confirmation leaked to boost");
    pad.wButtons = 0;
    tick();
    input.SetRumble(.5f, .7f);
    check(motors.wLeftMotorSpeed && motors.wRightMotorSpeed, "rumble before losing focus");
    input.HandleMessage(nullptr, WM_KILLFOCUS, 0, 0);
    check(!motors.wLeftMotorSpeed && !motors.wRightMotorSpeed, "rumble survived focus loss");
    pad.wButtons = XINPUT_GAMEPAD_Y;
    const auto away = tick();
    input.SetRumble(1,1);
    check(!input.Focused() && !away.throttle && !away.strafe && !away.switchView &&
          !motors.wLeftMotorSpeed && !motors.wRightMotorSpeed, "unfocused pad input or rumble");
    input.HandleMessage(nullptr, WM_SETFOCUS, 0, 0);
    check(!tick().switchView, "replayed a button pressed while unfocused");
    pad.wButtons = XINPUT_GAMEPAD_A;
    check(tick().boost && input.GamepadConnected(), "return from focus loss");
    connected = false;
    const auto lost = tick();
    check(input.GamepadLost() && !input.GamepadConnected() && !input.usingGamepad &&
          !lost.boost && !lost.throttle && !lost.strafe, "unplugged pad left active input");
    tick();
    check(!input.GamepadLost(), "repeated disconnect event");
    // Windows can assign a different XInput slot after reconnecting.
    slot = 2;
    connected = true;
    pad = {};
    pad.bRightTrigger = 255;
    pad.wButtons = XINPUT_GAMEPAD_RIGHT_SHOULDER;
    const auto again = tick();
    check(input.GamepadConnected() && !input.GamepadLost() && again.boost && again.throttle > .999f,
          "hot-plug failed to recover analog and button input");
    connected = false;
    tick();
    std::cout << "Nightline simulated XInput, hotkeys, menu and device transitions passed.\n";
#ifndef NIGHTLINE_CONTROL_REVIEW_STANDALONE
    TestXboxMenu();
#endif
}

#ifdef NIGHTLINE_CONTROL_REVIEW_STANDALONE
int main() {
    try { TestControlReview(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
    return 0;
}
#endif
