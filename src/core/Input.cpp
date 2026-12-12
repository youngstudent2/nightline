#include "Input.h"
#include "../gameplay/NeonFlight.h"
#include <windowsx.h>
#include <algorithm>
#include <cmath>

namespace ww {
namespace {
DirectX::XMFLOAT2 RadialStick(SHORT x, SHORT y) {
    constexpr float deadzone = 0.14f;
    const float nx = x / (x < 0 ? 32768.0f : 32767.0f);
    const float ny = y / (y < 0 ? 32768.0f : 32767.0f);
    const float magnitude = std::sqrt(nx * nx + ny * ny);
    if (magnitude <= deadzone) return {};
    const float scaled = std::min(1.0f, (magnitude - deadzone) / (1.0f - deadzone));
    return {nx * scaled / magnitude, ny * scaled / magnitude};
}

// Emulate a single D-pad direction for menu repeat, with hysteresis at
// neutral and at diagonals. Never synthesize flight button presses.
WORD MenuStick(DirectX::XMFLOAT2 v, WORD previous) {
    const float x=std::abs(v.x), y=std::abs(v.y);
    if(std::max(x,y)<(previous?.32f:.56f)) return 0;
    const WORD horizontal=v.x>0?XINPUT_GAMEPAD_DPAD_RIGHT:XINPUT_GAMEPAD_DPAD_LEFT;
    const WORD vertical=v.y>0?XINPUT_GAMEPAD_DPAD_UP:XINPUT_GAMEPAD_DPAD_DOWN;
    if(previous==horizontal && y<x+.14f) return horizontal;
    if(previous==vertical && x<y+.14f) return vertical;
    return x>y?horizontal:vertical;
}

float StickChange(DirectX::XMFLOAT2 a, DirectX::XMFLOAT2 b) {
    return std::abs(a.x - b.x) + std::abs(a.y - b.y);
}

bool ActivityKey(WPARAM key) {
    switch (key) {
    // Only taking the controls should disconnect an active pad. For
    // example F12 during a long straight cannot cancel a held throttle.
    case 'W': case 'A': case 'S': case 'D': case 'Q': case 'E':
    case VK_SHIFT: case VK_CONTROL: case VK_SPACE:
    case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT:
        return true;
    default:
        return false;
    }
}
}

Input::~Input() { StopRumble(); }

// XInput changes do not send WM_SETCURSOR. Refresh immediately on a
// device transition, but only on this game's visible client area.
// Do not touch the ShowCursor counter or reposition the mouse.
void Input::RefreshCursor(HWND window) const {
    POINT p{};
    RECT client{};
    if (!window || !GetCursorPos(&p) || WindowFromPoint(p) != window ||
        !ScreenToClient(window, &p) || !GetClientRect(window, &client) || !PtInRect(&client, p))
        return;
    SetCursor(HideClientCursor() ? nullptr : LoadCursor(nullptr, IDC_ARROW));
}

void Input::AnchorPointer() {
    // Resizing, changing focus or switching DPI can post a mouse move
    // even though the pointer hasn't moved on the desktop.
    if (focusedWindow_) anchorValid_ = GetCursorPos(&pointerAnchor_) != FALSE;
    cursorPos_ = {-1, -1};
    cursorOutside_ = true;
}

void Input::SelectDesktop() {
    usingGamepad = false;
    desktopActivity_ = true;
}

void Input::SetUiMode(bool enabled) {
    if(uiMode_ && !enabled) {
        // A used for Confirm (or RB used to pick a route) is not an
        // instruction to burn the capacitor on the first frame of flight.
        for(auto& pad : pads_) {
            pad.consumedBoost=pad.buttons & (XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_RIGHT_SHOULDER);
        }
    }
    uiMode_ = enabled;
    cursorOutside_ = true;
    mouseLeftDown_ = mouseLeftPressed_ = mouseLeftReleased_ = false;
    wheelDelta_ = 0;
    cursorPos_ = {-1, -1};
}

void Input::BeginFrame() {
    if (cursorOutside_) cursorPos_ = {-1, -1};
    mouseLeftPressed_ = mouseLeftReleased_ = false;
    wheelDelta_ = 0;
    pressed_.fill(false);
    mouseX_ = mouseY_ = 0;
    fullscreenPressed_ = false;
    desktopActivity_ = false;
}

void Input::SetKey(WPARAM key, bool down) {
    if (key >= down_.size()) return;
    if (down && !down_[key]) {
        pressed_[key] = true;
        if (ActivityKey(key) || key == VK_ESCAPE || (uiMode_ && (key == VK_RETURN || key == VK_BACK)))
            SelectDesktop();
    }
    down_[key] = down;
}

void Input::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    const bool hidden = HideClientCursor();
    switch (message) {
    case WM_SETFOCUS:
        focused_ = true;
        focusedWindow_ = window;
        if (usingGamepad) AnchorPointer();
        break;
    case WM_KILLFOCUS:
        focused_ = false;
        focusedWindow_ = nullptr;
        cursorOutside_ = true;
        anchorValid_ = false;
        mouseLeftDown_ = false;
        down_.fill(false);
        BeginFrame();
        StopRumble();
        ReleaseMouse(window);
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if ((lParam & (1LL << 30)) == 0 && (wParam == VK_F11 ||
            (wParam == VK_RETURN && (lParam & (1LL << 29)) != 0))) {
            fullscreenPressed_ = true;
        }
        SetKey(wParam, true);
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        SetKey(wParam, false);
        break;
    case WM_MOUSEMOVE: {
        POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (focused_ && !MouseCaptured() && (!window || GetCursorPos(&at))) {
            // Compare screen displacement with the takeover point. A stream
            // of duplicate client moves and tiny jitter cannot steal focus.
            if (usingGamepad && anchorValid_ &&
                (std::abs(at.x - pointerAnchor_.x) > 2 || std::abs(at.y - pointerAnchor_.y) > 2))
                SelectDesktop();
            if (!usingGamepad || !anchorValid_) {
                pointerAnchor_ = at;
                anchorValid_ = true;
            }
        }
        if (uiMode_ && !usingGamepad) {
            cursorOutside_ = false;
            cursorPos_ = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (mouseLeftDown_ && !(wParam & MK_LBUTTON)) {
                mouseLeftReleased_ = true;
                mouseLeftDown_ = false;
            }
            if (window) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                TrackMouseEvent(&track);
            }
        }
        break;
    }
    case WM_MOUSELEAVE:
        // Consume the final in-client drag sample even when MOVE and LEAVE arrive in one pump.
        cursorOutside_ = true;
        if (mouseLeftDown_) mouseLeftReleased_ = true;
        if (!mouseLeftReleased_) cursorPos_ = {-1, -1};
        mouseLeftDown_ = false;
        break;
    case WM_MOUSEWHEEL:
        if (focused_ && GET_WHEEL_DELTA_WPARAM(wParam)) SelectDesktop();
        if (uiMode_) {
            POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (!window || ScreenToClient(window, &at)) {
                cursorOutside_ = false;
                cursorPos_ = at;
            }
        }
        wheelDelta_ += GET_WHEEL_DELTA_WPARAM(wParam);
        break;
    case WM_LBUTTONUP:
        if (uiMode_) {
            cursorPos_ = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            mouseLeftReleased_ = true;
            mouseLeftDown_ = false;
        }
        break;
    case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:
        SelectDesktop();
        break;
    case WM_LBUTTONDOWN:
        SelectDesktop();
        if (uiMode_) {
            cursorOutside_ = false;
            pressPos_ = cursorPos_ = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            mouseLeftPressed_ = mouseLeftDown_ = true;
            break;
        }
        locked_ = true;
        if (window) {
            SetCapture(window);
            UpdateMouseClip(window);
            SetCursor(nullptr);
        }
        break;
    case WM_RBUTTONDOWN:
        SelectDesktop();
        if (uiMode_) break;
        dragging_ = true;
        if (window) {
            SetCapture(window);
            SetCursor(nullptr);
        }
        break;
    case WM_RBUTTONUP:
        if (uiMode_) break;
        if (locked_) dragging_ = false;
        else ReleaseMouse(window);
        break;
    case WM_CAPTURECHANGED:
        if (MouseCaptured()) ReleaseMouse(window);
        break;
    case WM_INPUT:
        if (focused_) {
            RAWINPUT raw{};
            UINT bytes = sizeof(raw);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &raw, &bytes,
                                sizeof(RAWINPUTHEADER)) == sizeof(raw) &&
                raw.header.dwType == RIM_TYPEMOUSE &&
                (raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0) {
                if (MouseCaptured()) {
                    mouseX_ += raw.data.mouse.lLastX;
                    mouseY_ += raw.data.mouse.lLastY;
                }
            }
        }
        break;
    }
    if (hidden != HideClientCursor()) RefreshCursor(window);
}

void Input::UpdateMouseClip(HWND window) const {
    if (!window || !locked_) return;
    RECT client{};
    GetClientRect(window, &client);
    POINT topLeft{client.left, client.top};
    POINT bottomRight{client.right, client.bottom};
    ClientToScreen(window, &topLeft);
    ClientToScreen(window, &bottomRight);
    const RECT screen{topLeft.x, topLeft.y, bottomRight.x, bottomRight.y};
    ClipCursor(&screen);
}

void Input::ReleaseMouse(HWND window) {
    const bool wasCaptured = MouseCaptured();
    if (window && locked_) ClipCursor(nullptr);
    locked_ = dragging_ = false;
    if (window && GetCapture() == window) ReleaseCapture();
    if (wasCaptured) RefreshCursor(window);
}

void Input::PollGamepads() {
    const bool wasUsingPad = usingGamepad;
    gamepadLost_=false;
    DWORD mostActive = XUSER_MAX_COUNT;
    DWORD firstConnected = XUSER_MAX_COUNT;
    float maxActivity = 0.0f;
    for (DWORD index = 0; index < XUSER_MAX_COUNT; ++index) {
        XINPUT_STATE state{};
        const Pad previous = pads_[index];
        Pad& pad = pads_[index];
        Pad& baseline = activityBaseline_[index];
        pad = {};
        if (XInputGetState(index, &state) != ERROR_SUCCESS) {
            if(index==activePad_ && previous.connected && usingGamepad)
                gamepadLost_=true;
            baseline = {};
            continue;
        }
        if (firstConnected == XUSER_MAX_COUNT) firstConnected = index;
        pad.connected = true;
        pad.left = RadialStick(state.Gamepad.sThumbLX, state.Gamepad.sThumbLY);
        pad.right = RadialStick(state.Gamepad.sThumbRX, state.Gamepad.sThumbRY);
        const auto cleanTrigger = [](BYTE raw) {
            const float n = static_cast<float>(raw) / 255.0f;
            return n <= 0.03f ? 0.0f : std::min(1.0f, (n - 0.03f) / 0.97f);
        };
        pad.leftTrigger = cleanTrigger(state.Gamepad.bLeftTrigger);
        pad.rightTrigger = cleanTrigger(state.Gamepad.bRightTrigger);
        pad.buttons = state.Gamepad.wButtons;
        pad.consumedBoost=previous.consumedBoost & pad.buttons;
        if (!previous.connected && uiMode_ && focused_ && activePad_>=XUSER_MAX_COUNT &&
             mostActive==XUSER_MAX_COUNT)
            mostActive=index;
        if(uiMode_ && (pad.buttons & 0x0f)==0) {
            pad.stickDirection=MenuStick(pad.left,previous.stickDirection);
            pad.buttons|=pad.stickDirection;
        }
        if (!focused_) {
            baseline = pad;
            continue;
        }
        pad.pressed = static_cast<WORD>(pad.buttons & ~previous.buttons);
        const float change = StickChange(pad.left, baseline.left) + StickChange(pad.right, baseline.right) +
                             std::abs(pad.leftTrigger - baseline.leftTrigger) +
                             std::abs(pad.rightTrigger - baseline.rightTrigger);
        const float activity = change + (pad.pressed ? 4.0f : 0.0f);
        if (activity > 0.06f) baseline = pad;
        // A release to neutral after a mouse click must not take the
        // pointer back from the player.
        const bool live = pad.pressed || pad.leftTrigger > .06f || pad.rightTrigger > .06f ||
                          StickChange(pad.left,{}) > .06f || StickChange(pad.right,{}) > .06f;
        if (live && activity > std::max(maxActivity, 0.06f)) {
            mostActive = index;
            maxActivity = activity;
        }
    }
    if (mostActive < XUSER_MAX_COUNT && !desktopActivity_ && !mouseLeftDown_) {
        if (activePad_ != mostActive) StopRumble();
        activePad_ = mostActive;
        usingGamepad = true;
    } else if (activePad_ >= XUSER_MAX_COUNT || !pads_[activePad_].connected) {
        activePad_ = firstConnected;
        usingGamepad = false;
    }
    if (usingGamepad != wasUsingPad) {
        if (usingGamepad) {
            // Controller flight never traps a previously locked mouse.
            if (MouseCaptured()) ReleaseMouse(focusedWindow_);
            AnchorPointer();
        }
        RefreshCursor(focusedWindow_);
    }
}

void Input::StopRumble() const { SetRumble(0.0f, 0.0f); }

void Input::SetRumble(float lowFreq, float highFreq) const {
    if (activePad_ >= XUSER_MAX_COUNT) return;
    if (!focused_ || !usingGamepad) lowFreq = highFreq = 0.0f;
    const auto motor = [](float strength) -> WORD {
        return strength > 0.0f ? static_cast<WORD>(std::min(strength, 1.0f) * 65535.0f) : 0;
    };
    XINPUT_VIBRATION vibration{motor(lowFreq), motor(highFreq)};
    XInputSetState(activePad_, &vibration);
}

bool Input::JustPressed(UINT key) const { return key < pressed_.size() && pressed_[key]; }

bool Input::GamepadJustPressed(WORD button) const {
    return focused_ && usingGamepad && activePad_ < XUSER_MAX_COUNT &&
           (pads_[activePad_].pressed & button) != 0;
}

bool Input::GamepadHeld(WORD button) const {
    return focused_ && usingGamepad && activePad_ < XUSER_MAX_COUNT && (pads_[activePad_].buttons & button) != 0;
}

NeonInput Input::Racer() const {
    NeonInput c;
    if (!focused_ || uiMode_) return c;
    if (usingGamepad && activePad_ < XUSER_MAX_COUNT) {
        const auto& pad = pads_[activePad_];
        c.throttle=pad.rightTrigger;
        c.brake=pad.leftTrigger;
        // Keep full stick authority for a hard turn and reduce overshoot
        // for small corrections. RB lets the thumb stay on the right stick.
        const auto shape=[](float x) {return x*(.66f+.34f*std::abs(x));};
        c.steer=shape(pad.left.x);
        c.pitch=shape(pad.left.y);
        c.strafe=shape(pad.right.x);
        c.lift=shape(pad.right.y);
        c.boost=(pad.buttons & ~pad.consumedBoost & (XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_RIGHT_SHOULDER))!=0;
        c.switchView=GamepadJustPressed(XINPUT_GAMEPAD_Y)||JustPressed('V')||JustPressed(VK_TAB);
    } else {
        c.throttle=float(Down('W'));
        c.brake=float(Down('S'));
        c.steer=float((Down('D')||Down(VK_RIGHT))-(Down('A')||Down(VK_LEFT)));
        c.pitch=float(Down(VK_UP)-Down(VK_DOWN));
        c.strafe=float(Down('E')-Down('Q'));
        c.lift=float(Down(VK_SPACE)-Down(VK_CONTROL));
        c.mouseX=float(mouseX_);
        c.mouseY=float(mouseY_);
        c.boost=Down(VK_SHIFT);
        c.switchView=JustPressed('V')||JustPressed(VK_TAB);
    }
    return c;
}

FlightControls Input::Flight() const {
    FlightControls controls;
    if (!focused_ || uiMode_) return controls;
    if (usingGamepad && activePad_ < XUSER_MAX_COUNT) {
        const Pad& pad = pads_[activePad_];
        const auto button = [&](WORD mask) { return (pad.buttons & mask) != 0; };
        // Left stick controls full 3D flight direction (+Y climb, -Y dive, +X right, -X left)
        controls.pitch = pad.left.y;
        controls.yaw = pad.left.x;
        // Right stick orbits the camera ONLY (+Y tilts view UP, -Y tilts view DOWN; never steers witch)
        controls.orbitX = pad.right.x;
        controls.orbitY = pad.right.y;
        controls.boost = pad.rightTrigger;
        controls.brake = pad.leftTrigger;
        controls.flap = GamepadJustPressed(XINPUT_GAMEPAD_A);
        controls.roll = static_cast<float>(button(XINPUT_GAMEPAD_RIGHT_SHOULDER) -
                                           button(XINPUT_GAMEPAD_LEFT_SHOULDER));
        controls.drift = button(XINPUT_GAMEPAD_B);
        controls.changeMode = GamepadJustPressed(XINPUT_GAMEPAD_Y);
        controls.scrub = static_cast<float>((button(XINPUT_GAMEPAD_DPAD_RIGHT) || Down(VK_OEM_6)) -
                                            (button(XINPUT_GAMEPAD_DPAD_LEFT) || Down(VK_OEM_4)));
        return controls;
    }
    controls.pitch = static_cast<float>(Down('W') - Down('S'));
    controls.yaw = static_cast<float>(Down('D') - Down('A'));
    controls.mouseX = static_cast<float>(mouseX_);
    controls.mouseY = static_cast<float>(mouseY_);
    controls.boost = Down(VK_SHIFT) ? 1.0f : 0.0f;
    controls.brake = Down(VK_CONTROL) ? 1.0f : 0.0f;
    controls.flap = JustPressed(VK_SPACE);
    controls.roll = static_cast<float>(Down('E') - Down('Q'));
    controls.drift = Down('C');
    controls.changeMode = JustPressed(VK_TAB);
    controls.scrub = static_cast<float>(Down(VK_OEM_6) - Down(VK_OEM_4));
    return controls;
}
}
