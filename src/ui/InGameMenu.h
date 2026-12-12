#pragma once
#include "../core/Input.h"
#include "../core/Settings.h"
#include "../render/DxContext.h"
#include "../world/TimeOfDay.h"
#include <d2d1_1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <map>
#include "../gameplay/NeonFlight.h"

namespace ww {
class InGameMenu {
public:
    enum class Screen { Closed, Pause, Settings, Home, Results };
    enum class Action { None, Race, Explore, Parade, Home };
    Action ConsumeAction() { auto a = pendingAction_; pendingAction_=Action::None; return a; }
    bool InHangar() const { return screen_==Screen::Home || (screen_==Screen::Settings && returnTo_==Screen::Home); }
    void District(const wchar_t* name) { district_=name; }
    void Stats(const NeonRace& result,bool traceFailed=false) { stats_=result; stats_.traceSaveFailed=traceFailed; }
    void Courses(bool west, size_t westCount, float eastBest, float westBest);
    void BestTimes(float eastBest, float westBest);
    [[nodiscard]] bool West() const { return west_; }
    void SetGamepad(bool pad);
    explicit InGameMenu(const GameSettings& applied, const RenderCapabilities* caps = nullptr)
        : applied_(applied), caps_(caps) {}
    void Show(Screen screen, float scrollPixels = 0);
    void Back();
    bool IsOpen() const { return screen_ != Screen::Closed; }
    void Resize(UINT width, UINT height);
    // Returns true when the player activates Quit.
    bool Update(const Input& input, GameSettings& settings, TimeOfDay& clock, float dt);
    UiOverlayFrame Frame(const GameSettings& settings, const TimeOfDay& clock, bool dxr, bool hdr,
                         float wallSeconds, bool fixedStep);
    void SaveFailed(bool failed);

private:
    const wchar_t* district_=L"中央运河";
    using Rect = D2D1_RECT_F;
    void CreateSurface();
    void Paint(const GameSettings& settings, const TimeOfDay& clock, bool dxr, bool hdr, bool fixedStep);
    Rect Panel() const;
    Rect View() const;
    Rect Item(int id) const;
    Rect CourseBounds() const;
    Rect Track(int id) const;
    float MaxScroll() const;
    int Hit(float x, float y) const;
    void RevealFocus();
    void RefreshPending(const GameSettings& settings);
    void Adjust(int id, int direction, float fraction, GameSettings& settings, TimeOfDay& clock);
    bool Activate(int id, GameSettings& settings, TimeOfDay& clock);
    void Text(std::wstring_view str, Rect box, float size, unsigned rgb, bool bold = false,
              DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING);
    void Box(Rect box, float radius, unsigned rgb, float alpha, bool outline = false);
    void Line(float x, float y, float endX, float endY, unsigned rgb, float alpha, float stroke = 1);
    void Disc(float x, float y, float radius, unsigned rgb, float alpha);
    void PadKey(std::wstring_view key, float x, float y);
    void PadHints(float x);
    void DrawFlightGuide();
    void DrawPadGuide();
    void DrawKeyboardGuide();
    void Keycap(std::wstring_view key, float x, float y, float width);
    void Emblem(float x, float y, float radius);
    void DrawLaunch();
    int Choices() const;
    Action pendingAction_=Action::None;
    Screen returnTo_=Screen::Pause;
    NeonRace stats_;
    size_t westCount_ = 0;
    float eastBest_ = 0, westBest_ = 0;
    bool west_ = false, completedWest_ = false;
    bool gamepad_=false;
    void DrawSettings(const GameSettings& settings, const TimeOfDay& clock);

    GameSettings applied_;
    const RenderCapabilities* caps_;
    std::vector<std::wstring> pending_;
    Screen screen_ = Screen::Closed;
    bool dirty_ = true, saveFailed_ = false, pointerActive_ = false;
    UINT width_ = 0, height_ = 0;
    float scale_ = 1, w_ = 0, h_ = 0, scroll_ = 0, scrollGoal_ = 0;
    int focus_ = 0, hover_ = -99, drag_ = -1, heldDirection_ = 0;
    float repeatIn_ = 0, fpsTime_ = 0;
    int fpsFrames_ = 0, fps_ = 0, clockTenths_ = -1;
    POINT lastMouse_{-1,-1};
    Microsoft::WRL::ComPtr<ID2D1Factory1> d2d_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic_;
    Microsoft::WRL::ComPtr<IWICBitmap> bitmap_;
    Microsoft::WRL::ComPtr<IWICBitmapLock> lock_;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> shade_, glass_;
    std::wstring font_;
    std::map<std::pair<int,bool>, Microsoft::WRL::ComPtr<IDWriteTextFormat>> formats_;
};
}
