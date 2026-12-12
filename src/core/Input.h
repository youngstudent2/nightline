#pragma once
#include <Windows.h>
#include <Xinput.h>
#include <array>
#include <DirectXMath.h>

namespace ww {
struct NeonInput;
struct FlightControls {
    float pitch = 0.0f, yaw = 0.0f, boost = 0.0f, brake = 0.0f;
    float mouseX = 0.0f, mouseY = 0.0f, roll = 0.0f, scrub = 0.0f;
    float orbitX = 0.0f, orbitY = 0.0f;
    bool flap = false, drift = false, changeMode = false;
};

class Input {
public:
    ~Input();
    void BeginFrame();
    void SetUiMode(bool enabled);
    bool Down(UINT key) const { return key < down_.size() && down_[key]; }
    bool GamepadHeld(WORD button) const;
    POINT MousePos() const { return cursorPos_; }
    POINT MousePressPos() const { return pressPos_; }
    bool MouseLeftDown() const { return mouseLeftDown_; }
    bool MouseLeftPressed() const { return mouseLeftPressed_; }
    bool MouseLeftReleased() const { return mouseLeftReleased_; }
    int MouseWheelDelta() const { return wheelDelta_; }
    void PollGamepads();
    [[nodiscard]] bool GamepadConnected() const {
        return activePad_ < XUSER_MAX_COUNT && pads_[activePad_].connected;
    }
    [[nodiscard]] bool GamepadLost() const { return gamepadLost_; }
    void HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void UpdateMouseClip(HWND window) const;
    void ReleaseMouse(HWND window);
    void SetRumble(float lowFreq, float highFreq) const;
    [[nodiscard]] bool JustPressed(UINT key) const;
    [[nodiscard]] bool GamepadJustPressed(WORD button) const;
    [[nodiscard]] bool FullscreenPressed() const { return fullscreenPressed_; }
    [[nodiscard]] bool MouseCaptured() const { return locked_ || dragging_; }
    [[nodiscard]] bool HideClientCursor() const { return focused_ && (usingGamepad || MouseCaptured()); }
    [[nodiscard]] FlightControls Flight() const;

    NeonInput Racer() const;
    bool Focused() const { return focused_; }
    bool usingGamepad = false;

private:
    struct Pad {
        DirectX::XMFLOAT2 left{}, right{};
        float leftTrigger = 0.0f, rightTrigger = 0.0f;
        WORD buttons = 0, pressed = 0, stickDirection = 0, consumedBoost = 0;
        bool connected = false;
    };

    void SetKey(WPARAM key, bool down);
    void StopRumble() const;
    void SelectDesktop();
    void RefreshCursor(HWND window) const;
    void AnchorPointer();

    std::array<bool, 256> down_{}, pressed_{};
    std::array<Pad, XUSER_MAX_COUNT> pads_{};
    std::array<Pad, XUSER_MAX_COUNT> activityBaseline_{};
    DWORD activePad_ = XUSER_MAX_COUNT;
    HWND focusedWindow_ = nullptr;
    POINT pointerAnchor_{};
    bool anchorValid_ = false, desktopActivity_ = false;
    POINT cursorPos_{-1, -1}, pressPos_{};
    bool cursorOutside_ = true;
    bool uiMode_ = false, mouseLeftDown_ = false, mouseLeftPressed_ = false, mouseLeftReleased_ = false;
    int mouseX_ = 0, mouseY_ = 0, wheelDelta_ = 0;
    bool gamepadLost_ = false;
    bool locked_ = false, dragging_ = false, fullscreenPressed_ = false, focused_ = false;
};
}
