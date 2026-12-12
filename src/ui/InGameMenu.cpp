#include "InGameMenu.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace ww {
using Microsoft::WRL::ComPtr;
namespace {
using Rect = D2D1_RECT_F;
constexpr unsigned Ivory = 0xf4f2ea, Gold = 0x58fce4, Mist = 0xb2c2d2, Slate = 0x9fb3cc;
constexpr unsigned Aqua = 0x5ceee5, Edge = 0xdae8ff;
constexpr int CourseButton = -3, BackButton = -2, DefaultsButton = -1, Outside = -99;
constexpr float RowHeight = 64, SectionHeight = 74;
enum Row { Exposure, ContactShadows, Ddgi, ClusteredLights, PhysicalAtmosphere, FroxelFog, CloudShadows, Ev, Bloom, Halation, Flare, Lut, Ink, Dof, Aperture, Sharpen, Weather, Hour, PauseTime,
           Hud, Vsync, Fullscreen, Upscale, Quality, Blur, Vrs, Reflex, Mute, Dxr, FrameGen, Hdr, Resolution, Rumble, RowCount };
struct Control {
    const wchar_t* label;
    const wchar_t* english;
    bool GameSettings::*toggle = nullptr;
    const OpticalSlider* slider = nullptr;
};
constexpr Control rows[] = {
    {L"自动曝光", L"Auto Exposure", &GameSettings::autoExposure},
    {L"接触阴影", L"Contact Shadows", &GameSettings::contactShadows},
    {L"全局光照", L"DDGI", &GameSettings::ddgiEnabled},
    {L"城市多光源 (Forward+)", L"Clustered Lights", &GameSettings::clusteredLights},
    {L"物理大气散射 (Hillaire 4-LUT)", L"Hillaire Atmosphere", &GameSettings::physicalAtmosphere},
    {L"Froxel 3D 体积雾与光柱", L"Froxel Fog", &GameSettings::froxelFog},
    {L"实时云层地面投影", L"Cloud Shadows", &GameSettings::cloudShadows},
    {L"曝光补偿", L"Exposure Value", nullptr, &OpticalSliders[0]},
    {L"泛光强度", L"Bloom", nullptr, &OpticalSliders[1]},
    {L"胶片暖晕", L"Halation", nullptr, &OpticalSliders[2]},
    {L"光学眩光", L"Lens Flare", nullptr, &OpticalSliders[3]},
    {L"3D LUT 调色强度", L"Color Grading", nullptr, &OpticalSliders[4]},
    {L"轮廓勾线", L"Silhouette Ink", nullptr, &OpticalSliders[5]},
    {L"景深模式", L"Bokeh DoF"}, {L"景深光圈大小", L"Aperture", nullptr, &OpticalSliders[6]},
    {L"TAA 锐化", L"Temporal Sharpening", nullptr, &OpticalSliders[7]},
    {L"天气系统", L"Weather"},
    {L"昼夜时刻", L"Time of Day"}, {L"暂停时间流动", L"Pause Time"},
    {L"显示飞行 HUD", L"Flight HUD", &GameSettings::showHud},
    {L"垂直同步", L"VSync", &GameSettings::vsync},
    {L"无边框全屏", L"Borderless Fullscreen", &GameSettings::fullscreen},
    {L"时域超分辨率", L"Upscaler"}, {L"渲染质量", L"Upscale Quality"},
    {L"动态模糊", L"Motion Blur", nullptr, &OpticalSliders[8]},
    {L"可变速率着色", L"VRS Tier 2", &GameSettings::vrsEnabled},
    {L"Reflex 低延迟", L"NVIDIA Reflex"},
    {L"游戏静音", L"Mute Audio", &GameSettings::muteAudio},
    {L"DXR 硬件光追", L"Ray Tracing", &GameSettings::dxrEnabled},
    {L"DLSS 帧生成", L"NVIDIA DLSS-FG", &GameSettings::dlssFrameGen},
    {L"HDR10 显示输出", L"Display Output"}, {L"启动分辨率", L"Launch Resolution"},
    {L"手柄振动", L"Xbox Controller Vibration", &GameSettings::controllerRumble},
};
static_assert(std::size(rows) == RowCount);
constexpr std::pair<unsigned,unsigned> resolutions[] = {{1280,720}, {1600,900}, {1920,1080}, {2560,1440}, {3840,2160}};
constexpr const wchar_t* weatherLabels[] = {L"晴朗", L"多云", L"降雨", L"雷暴", L"飘雪"};
constexpr const wchar_t* dofLabels[] = {L"关", L"自动 (悬停)", L"常开"};
constexpr const wchar_t* upscaleLabels[] = {L"关", L"TAAU", L"FSR 3.1", L"DLSS"};
constexpr const wchar_t* qualityLabels[] = {L"原生 AA", L"质量", L"均衡", L"性能", L"动态 (DRS)"};
constexpr const wchar_t* reflexLabels[] = {L"关", L"开", L"开 + Boost"};
constexpr const wchar_t* hdrLabels[] = {L"自动", L"开启", L"关闭"};
bool IsSlider(int id) { return id >= 0 && id < RowCount && (rows[id].slider || id == Hour); }
bool Contains(Rect r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
D2D1_COLOR_F Color(unsigned rgb, float alpha = 1) { return D2D1::ColorF(rgb, alpha); }
float MidY(Rect r) { return (r.top + r.bottom) * 0.5f; }
}

void InGameMenu::Courses(bool west, size_t westCount, float eastBest, float westBest) {
    westCount_ = westCount;
    west_ = west && westCount != 0;
    BestTimes(eastBest, westBest);
    dirty_ = true;
}

void InGameMenu::BestTimes(float eastBest, float westBest) {
    if (eastBest_ == eastBest && westBest_ == westBest) return;
    eastBest_ = eastBest;
    westBest_ = westBest;
    dirty_ = true;
}

void InGameMenu::SetGamepad(bool pad) {
    if (pad == gamepad_) return;
    gamepad_ = pad;
    dirty_ = true;
    heldDirection_ = 0;
    if (pad) {
        // In particular, a mouse drag must never eat a pad's A/B press.
        hover_ = Outside;
        pointerActive_ = false;
        drag_ = -1;
        RevealFocus();
    }
}

void InGameMenu::Show(Screen screen, float scrollPixels) {
    screen_ = screen;
    if (screen == Screen::Results) completedWest_ = west_;
    focus_ = 0;
    // A click on the previous screen can overlap an unrelated choice here.
    // Keep keyboard focus until the pointer moves or the player clicks again.
    pointerActive_ = false;
    hover_ = Outside;
    drag_ = -1;
    heldDirection_ = 0;
    scroll_ = scrollGoal_ = std::clamp(scrollPixels / scale_, 0.0f, MaxScroll());
    lock_.Reset();
    dirty_ = true;
}

int InGameMenu::Choices() const {
    return screen_==Screen::Results ? 3 : 5;
}

void InGameMenu::Back() {
    if (screen_==Screen::Settings) {
        Show(returnTo_);
        focus_=3;
    } else if (screen_==Screen::Home) {
        pointerActive_=false;
        hover_=Outside;
        focus_=Choices()-1;
        dirty_=true;
    } else if (screen_==Screen::Results) {
        pendingAction_=Action::Home;
        Show(Screen::Home);
    } else Show(IsOpen() ? Screen::Closed : Screen::Pause);
}

void InGameMenu::Resize(UINT width, UINT height) {
    if (!width || !height || (width == width_ && height == height_)) return;
    width_ = width;
    height_ = height;
    scale_ = std::clamp(static_cast<float>(height) / 1080.0f, 0.72f, 2.0f);
    // Preserve the controls' minimum logical canvas on small windowed clients.
    scale_ = std::min({scale_, width / 720.0f, height / 920.0f});
    w_ = width / scale_;
    h_ = height / scale_;
    lock_.Reset();
    shade_.Reset();
    glass_.Reset();
    brush_.Reset();
    target_.Reset();
    bitmap_.Reset();
    scroll_ = scrollGoal_ = std::min(scrollGoal_, MaxScroll());
    dirty_ = true;
}

Rect InGameMenu::Panel() const {
    const float width = std::min(w_ - 56, std::clamp(w_ * 0.38f, 470.0f, 760.0f));
    return {28, 28, 28 + width, h_ - 28};
}

Rect InGameMenu::View() const {
    auto p = Panel();
    return {p.left + 24, p.top + 108, p.right - 24,
            p.bottom - (pending_.empty() && !saveFailed_ ? 50.0f : 110.0f)};
}

Rect InGameMenu::Item(int id) const {
    const auto p = Panel();
    if (screen_ != Screen::Settings) {
        const float left=w_*.064f;
        const float top=h_*.454f+float(id)*69;
        return {left,top,left+415,top+58};
    }
    if (id == BackButton) return {p.left + 24, p.top + 24, p.left + 103, p.top + 60};
    if (id == DefaultsButton) return {p.right - 124, p.top + 24, p.right - 24, p.top + 60};
    auto v = View();
    const float y = v.top + SectionHeight + RowHeight * id + (id >= Dxr ? SectionHeight : 0) - scroll_;
    return {v.left, y, v.right - 10, y + RowHeight};
}

// The route selector is a secondary action of the race row, not an extra
// stop in the vertical keyboard / gamepad navigation order.
Rect InGameMenu::CourseBounds() const {
    const auto start = Item(0);
    return {start.left, start.top-110, start.right, start.top-61};
}

Rect InGameMenu::Track(int id) const {
    auto r = Item(id);
    const float y = MidY(r);
    return {r.left + (r.right - r.left) * 0.53f, y - 14, r.right - 86, y + 14};
}

float InGameMenu::MaxScroll() const {
    auto v = View();
    return std::max(0.0f, static_cast<int>(RowCount) * RowHeight + 2 * SectionHeight - (v.bottom - v.top));
}

int InGameMenu::Hit(float x, float y) const {
    if (screen_ == Screen::Home && westCount_ && Contains(CourseBounds(),x,y)) return CourseButton;
    if (screen_ == Screen::Settings) {
        for (int i : {BackButton, DefaultsButton}) if (Contains(Item(i), x, y)) return i;
        if (!Contains(View(), x, y)) return Outside;
    }
    const int count = screen_ == Screen::Settings ? int(RowCount) : Choices();
    for (int i = 0; i < count; ++i) if (Contains(Item(i), x, y)) return i;
    return Outside;
}

void InGameMenu::RevealFocus() {
    if (screen_ != Screen::Settings || focus_ < 0) return;
    const auto v = View(), r = Item(focus_);
    float goal = scroll_;
    if (r.top < v.top) goal -= v.top - r.top;
    if (r.bottom > v.bottom) goal += r.bottom - v.bottom;
    if (focus_ == 0) goal = 0;
    scrollGoal_ = std::clamp(goal, 0.0f, MaxScroll());
}

void InGameMenu::RefreshPending(const GameSettings& settings) {
    auto labels = PendingRestartLabels(applied_, settings);
    if (labels == pending_) return;
    const bool atBottom = scrollGoal_ >= MaxScroll() - 0.5f;
    pending_ = std::move(labels);
    if (atBottom) scroll_ = scrollGoal_ = MaxScroll();
    else {
        scroll_ = std::min(scroll_, MaxScroll());
        scrollGoal_ = std::min(scrollGoal_, MaxScroll());
        if (focus_ >= Dxr && screen_ == Screen::Settings) RevealFocus();
    }
    dirty_ = true;
}

void InGameMenu::SaveFailed(bool failed) {
    if (saveFailed_ != failed) { saveFailed_ = failed; dirty_ = true; }
}

void InGameMenu::Adjust(int id, int direction, float fraction, GameSettings& settings, TimeOfDay& clock) {
    if (id < 0 || id >= RowCount) return;
    const auto& row = rows[id];
    if (IsSlider(id)) {
        const float value = row.slider ? settings.*row.slider->field : clock.Hours();
        const float low = row.slider ? row.slider->low : 0, high = row.slider ? row.slider->high : 24;
        const float units = (id == Hour || id == Aperture) ? 10.0f : 100.0f;
        float step = 0.02f;
        if (id == Hour || id == Aperture) step = 0.5f;
        else if (id == Ev || id == Bloom || id == Lut) step = 0.05f;
        else if (id == Flare) step = 0.01f;
        const float next = direction ? value + direction * step : std::lerp(low, high, std::clamp(fraction, 0.0f, 1.0f));
        const float snapped = std::clamp(std::round(next * units) / units, low, high);
        if (id == Hour) clock.SetHours(snapped);
        else settings.*row.slider->field = snapped;
    } else if (row.toggle) settings.*row.toggle = !(settings.*row.toggle);
    else if (id == PauseTime) clock.SetPaused(!clock.Paused());
    else if (id == Weather) settings.weather = CycleWeather(settings.weather, direction);
    else if (id == Dof) settings.dofMode = static_cast<DofMode>((static_cast<int>(settings.dofMode) + direction + 3) % 3);
    else if (id == Upscale) settings.SetUpscaler(static_cast<UpscalerMode>((int(settings.upscaler) + direction + 4) % 4));
    else if (id == Quality) settings.upscaleQuality = static_cast<UpscaleQuality>((int(settings.upscaleQuality) + direction + 5) % 5);
    else if (id == Reflex) settings.reflexMode = static_cast<ReflexMode>((int(settings.reflexMode) + direction + 3) % 3);
    else if (id == Hdr) settings.hdrMode = static_cast<HdrMode>((static_cast<int>(settings.hdrMode) + direction + 3) % 3);
    else if (id == Resolution) {
        const auto it = std::find(std::begin(resolutions), std::end(resolutions),
                                  std::pair{settings.launchWidth, settings.launchHeight});
        constexpr int count = static_cast<int>(std::size(resolutions));
        int i = it == std::end(resolutions) ? (direction > 0 ? -1 : 0) : static_cast<int>(it - resolutions);
        const auto [width, height] = resolutions[(i + direction + count) % count];
        settings.launchWidth = width;
        settings.launchHeight = height;
    }
    dirty_ = true;
}

bool InGameMenu::Activate(int id, GameSettings& settings, TimeOfDay& clock) {
    if (screen_!=Screen::Settings) {
        if (screen_==Screen::Pause && id==0) { Show(Screen::Closed); return false; }
        if ((screen_==Screen::Pause && id==3) || (screen_==Screen::Home && id==3)) {
            returnTo_=screen_;
            Show(Screen::Settings);
            return false;
        }
        if (id==Choices()-1 && screen_!=Screen::Home) {
            pendingAction_=Action::Home;
            Show(Screen::Home);
            return false;
        }
        if (screen_==Screen::Home && id==4) return true;
        pendingAction_ = screen_==Screen::Home && id==2 ? Action::Parade :
                         id==(screen_==Screen::Pause?1:0) ? Action::Race : Action::Explore;
        Show(Screen::Closed);
        return false;
    }
    if (id == BackButton) Back();
    else if (id == DefaultsButton) {
        settings = {};
        clock.SetHours(22.5f);
        clock.SetPaused(true);
        dirty_ = true;
    } else Adjust(id, 1, 0, settings, clock);
    return false;
}

bool InGameMenu::Update(const Input& input, GameSettings& settings, TimeOfDay& clock, float dt) {
    if (!IsOpen()) return false;
    RefreshPending(settings);
    if (input.GamepadJustPressed(XINPUT_GAMEPAD_B) || input.JustPressed(VK_BACK)) { Back(); return false; }
    const bool pickCourse = westCount_ && (screen_ == Screen::Home || screen_ == Screen::Results);
    if (pickCourse && (input.GamepadJustPressed(XINPUT_GAMEPAD_LEFT_SHOULDER) ||
                       input.GamepadJustPressed(XINPUT_GAMEPAD_RIGHT_SHOULDER))) {
        // Two courses, so either cyclic direction selects the other one.
        west_ = !west_;
        focus_ = 0;
        hover_ = Outside;
        pointerActive_ = false;
        heldDirection_ = 0;
        dirty_ = true;
        return false;
    }
    POINT pos = input.MousePos();
    const float x = pos.x / scale_, y = pos.y / scale_;
    const bool moved = pos.x != lastMouse_.x || pos.y != lastMouse_.y;
    lastMouse_ = pos;
    if ((!gamepad_ && moved) || input.MouseLeftPressed() || input.MouseWheelDelta()) pointerActive_ = true;
    if (screen_ == Screen::Settings && Contains(Panel(), x, y) && input.MouseWheelDelta()) {
        scrollGoal_ = std::clamp(scrollGoal_ - 112.0f * input.MouseWheelDelta() / WHEEL_DELTA, 0.0f, MaxScroll());
    }
    if (scrollGoal_ != scroll_) {
        scroll_ = std::lerp(scroll_, scrollGoal_, 1.0f - std::exp(-22.0f * dt));
        if (std::abs(scroll_ - scrollGoal_) < 0.3f) scroll_ = scrollGoal_;
        dirty_ = true;
    }
    const int hit = Hit(x, y);
    if (pointerActive_ && hit != hover_ && drag_ < 0) {
        hover_ = hit;
        if (hit != Outside) focus_ = hit == CourseButton ? 0 : hit;
        dirty_ = true;
    }
    if (input.MouseLeftPressed()) {
        const auto press = input.MousePressPos();
        const float px = press.x / scale_, py = press.y / scale_;
        const int clicked = Hit(px, py);
        if (clicked == CourseButton) {
            west_ = !west_;
            focus_ = 0;
            dirty_ = true;
            return false;
        }
        if (clicked != Outside) {
            focus_ = clicked;
            dirty_ = true;
            if (screen_ == Screen::Settings && IsSlider(clicked)) {
                const auto t = Track(clicked);
                if (px >= t.left - 10.0f && px <= t.right + 10.0f && py >= t.top - 4.0f && py <= t.bottom + 4.0f)
                    drag_ = clicked;
            } else return Activate(clicked, settings, clock);
        }
    }
    if (drag_ >= 0) {
        if (input.MouseLeftDown() || input.MouseLeftReleased()) {
            const auto track = Track(drag_);
            if (moved || input.MouseLeftPressed() || input.MouseLeftReleased())
                Adjust(drag_, 0, (x - track.left) / (track.right - track.left), settings, clock);
        }
        if (!input.MouseLeftDown()) drag_ = -1;
        return false;
    }

    constexpr UINT arrow[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT};
    constexpr UINT letter[] = {'W','S','A','D'};
    constexpr WORD pad[] = {XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN,
                            XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT};
    int direction = 0;
    for (int i = 0; i < 4; ++i) {
        if (input.JustPressed(arrow[i]) || input.JustPressed(letter[i]) || input.GamepadJustPressed(pad[i])) {
            direction = i + 1;
            heldDirection_ = direction;
            repeatIn_ = 0.34f;
            break;
        }
        if (heldDirection_ == i + 1 && !input.Down(arrow[i]) && !input.Down(letter[i]) && !input.GamepadHeld(pad[i]))
            heldDirection_ = 0;
    }
    if (!direction && heldDirection_ && (repeatIn_ -= dt) <= 0) {
        if (heldDirection_ <= 2 || (screen_ == Screen::Settings && IsSlider(focus_))) direction = heldDirection_;
        repeatIn_ = 0.07f;
    }
    if (direction) {
        pointerActive_ = false;
        hover_ = Outside;
        dirty_ = true;
        if (direction <= 2) {
            const int first = screen_ == Screen::Settings ? BackButton : 0;
            const int last = screen_ == Screen::Settings ? RowCount - 1 : Choices()-1;
            focus_ += direction == 1 ? -1 : 1;
            if (focus_ < first) focus_ = last;
            if (focus_ > last) focus_ = first;
            RevealFocus();
        } else if (screen_ == Screen::Settings) Adjust(focus_, direction == 3 ? -1 : 1, 0, settings, clock);
        else if (pickCourse && focus_ == 0) west_ = !west_;
    }
    if (input.JustPressed(VK_SPACE) || (input.JustPressed(VK_RETURN) && !input.FullscreenPressed()) ||
        input.GamepadJustPressed(XINPUT_GAMEPAD_A)) return Activate(focus_, settings, clock);
    return false;
}

void InGameMenu::CreateSurface() {
    if (!d2d_) {
        CheckHr(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf()), "Create D2D factory");
        CheckHr(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(write_.GetAddressOf())), "Create DirectWrite factory");
        CheckHr(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&wic_)), "Create menu WIC factory");
        ComPtr<IDWriteFontCollection> fonts;
        CheckHr(write_->GetSystemFontCollection(&fonts), "Read system fonts");
        UINT index{};
        BOOL found{};
        CheckHr(fonts->FindFamilyName(L"Microsoft YaHei UI", &index, &found), "Find menu font");
        font_ = found ? L"Microsoft YaHei UI" : L"Segoe UI";
    }
    CheckHr(wic_->CreateBitmap(width_, height_, GUID_WICPixelFormat32bppPBGRA,
            WICBitmapCacheOnLoad, &bitmap_), "Create menu bitmap");
    const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    CheckHr(d2d_->CreateWicBitmapRenderTarget(bitmap_.Get(), props, &target_), "Create WIC render target");
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    CheckHr(target_->CreateSolidColorBrush(Color(Ivory), &brush_), "Create menu brush");
    const auto gradient = [&](const D2D1_GRADIENT_STOP (&stops)[2], D2D1_POINT_2F start, D2D1_POINT_2F end,
                              ComPtr<ID2D1LinearGradientBrush>& output) {
        ComPtr<ID2D1GradientStopCollection> collection;
        CheckHr(target_->CreateGradientStopCollection(stops, 2, &collection), "Create menu gradient stops");
        CheckHr(target_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(start, end),
                collection.Get(), &output), "Create menu gradient");
    };
    const auto p = Panel();
    gradient({{0,Color(0x030914,0.99f)}, {1,Color(0x03061a,0)}}, {0,0}, {std::max(800.f,w_*.62f),0}, shade_);
    gradient({{0,Color(0x202e49,0.92f)}, {1,Color(0x0e1422,0.84f)}},
             {p.left,p.top}, {p.right,p.bottom}, glass_);
}

void InGameMenu::Box(Rect r, float radius, unsigned rgb, float alpha, bool outline) {
    brush_->SetColor(Color(rgb, alpha));
    const auto shape = D2D1::RoundedRect(r, radius, radius);
    if (outline) target_->DrawRoundedRectangle(shape, brush_.Get(), 1);
    else target_->FillRoundedRectangle(shape, brush_.Get());
}
void InGameMenu::Line(float x, float y, float endX, float endY, unsigned rgb, float alpha, float stroke) {
    brush_->SetColor(Color(rgb, alpha));
    target_->DrawLine({x,y}, {endX,endY}, brush_.Get(), stroke);
}
void InGameMenu::Disc(float x, float y, float radius, unsigned rgb, float alpha) {
    brush_->SetColor(Color(rgb, alpha));
    target_->FillEllipse(D2D1::Ellipse({x,y}, radius, radius), brush_.Get());
}

void InGameMenu::Text(std::wstring_view str, Rect box, float size, unsigned rgb, bool bold, DWRITE_TEXT_ALIGNMENT align) {
    const auto key = std::pair{static_cast<int>(size), bold};
    auto& format = formats_[key];
    if (!format) {
        CheckHr(write_->CreateTextFormat(font_.c_str(), nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"zh-CN", &format), "Create menu text format");
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    format->SetTextAlignment(align);
    brush_->SetColor(Color(rgb));
    target_->DrawText(str.data(), static_cast<UINT32>(str.size()), format.Get(), box, brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

// A four-point compass rose drawn in the same ink as the focus markers.
void InGameMenu::Emblem(float x, float y, float r) {
    for (int i = 0; i < 4; ++i) {
        const float a = i * DirectX::XM_PIDIV2;
        const float u = std::sin(a), v = std::cos(a);
        Line(x + u*r, y + v*r, x + v*r*0.22f, y - u*r*0.22f, Gold, 0.88f, 1.5f);
        Line(x + u*r, y + v*r, x - v*r*0.22f, y + u*r*0.22f, Gold, 0.65f);
    }
    Disc(x,y,2,Gold,1);
}

void InGameMenu::PadKey(std::wstring_view key, float x, float y) {
    constexpr unsigned ink = 0x081521;
    if (key.size() == 1) {
        const unsigned color = key == L"A" ? 0x80ed88 : key == L"B" ? 0xff8279 :
                               key == L"X" ? 0x70bcff : 0xffd361;
        Disc(x,y,13,ink,.95f);
        Disc(x,y,11,color,1);
        Text(key,{x-11,y-12,x+11,y+11},15,ink,true,DWRITE_TEXT_ALIGNMENT_CENTER);
    } else {
        Rect bounds{x-18,y-11,x+18,y+11};
        Box(bounds,5,ink,.90f);
        Box(bounds,5,Edge,.85f,true);
        Text(key,bounds,13,Ivory,true,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

void InGameMenu::PadHints(float x) {
    const auto label = [&](std::wstring_view words,float offset,float y,float width,unsigned color=Ivory) {
        Text(words,{x+offset,y-16,x+offset+width,y+16},17,color,true);
    };
    const float y=h_-82;
    // A real D-pad silhouette reads as directions at a glance.
    Disc(x+19,y,21,0x09152a,.94f);
    Box({x+13,y-16,x+25,y+16},2,0xb3cadd,.91f);
    Box({x+3,y-6,x+35,y+6},2,0xb3cadd,.91f);
    Disc(x+19,y,4,0x132a39,1);
    label(L"选择",56,y,58);
    if(westCount_) {
        PadKey(L"LB",x+153,y);
        PadKey(L"RB",x+197,y);
        label(L"切换航线",231,y,90);
    }
    const float action=westCount_?337.f:143.f;
    PadKey(L"A",x+action,y); label(L"确认",action+21,y,55);
    PadKey(L"B",x+action+104,y);
    label(screen_==Screen::Home?L"选中退出":L"主菜单",action+125,y,91);
}

#include "FlightGuide.inl"

void InGameMenu::DrawLaunch() {
    const float x=Item(0).left;
    const bool home=screen_==Screen::Home;
    const bool result=screen_==Screen::Results;
    const auto* course = (result ? completedWest_ : west_) ? L"西岸长航线" : L"环港计时赛";
    const float y=Item(0).top;
    const unsigned accent=0x67ffe0, ink=0x07111e, white=0xf7fbff;
    auto timeText=[](float sec) {
        if(sec<=0) return std::wstring(L"––  :  –– . ––");
        const int cs=int(sec*100);
        return std::format(L"{:02d}:{:02d}.{:02d}",cs/6000,(cs/100)%60,cs%100);
    };
    auto condensed=[&](std::wstring_view s, Rect r, float size, unsigned rgb) {
        ComPtr<IDWriteTextFormat> f;
        CheckHr(write_->CreateTextFormat(L"Arial",nullptr,DWRITE_FONT_WEIGHT_BLACK,
                DWRITE_FONT_STYLE_ITALIC,DWRITE_FONT_STRETCH_NORMAL,size,L"en-US",&f),"Race title font");
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        brush_->SetColor(Color(rgb));
        target_->DrawText(s.data(),UINT32(s.size()),f.Get(),r,brush_.Get());
    };
    for(int i=0;i<3;i++) {
        float a=x+i*15.f;
        Line(a,70,a+13,46,i==2?white:accent,1,9);
    }
    Text(L"夜 航 线     /     N I G H T L I N E", {x+72,37,x+570,79},18,white,true);
    if(result) {
        Text(stats_.newBest ? L"刷新纪录     /     NEW BEST" : L"赛道完成     /     FINISH", {x,y-291,x+620,y-221},27,accent,true);
        condensed(timeText(stats_.elapsed),{x-3,y-230,x+650,y-109},94,white);
        Text(std::format(L"精准穿门   {} / {}       复位罚时   +{:.0f} 秒",stats_.perfectCount,stats_.next,stats_.penalty),
                {x,y-107,x+620,y-61},22,white,true);
        const auto best=stats_.saveFailed ? L"纪录写入失败" : stats_.traceSaveFailed ? L"成绩已保存，航迹写入失败" : L"个人最佳   "+timeText(stats_.best);
        Text(std::format(L"{}    /    {}",course,best), {x,y-65,x+620,y-22},18,accent,true);
    } else {
        Text(home? L"雾港 · 第七航区" : L"飞 行 暂 停", {x+3,y-286,x+510,y-232},24,accent,true);
        condensed(home ? L"NIGHTLINE" : L"PAUSED", {x-5,y-251,x+685,y-101}, home?98.f:110.f,white);
        if (home) {
            const auto bar = CourseBounds();
            const bool hover = hover_ == CourseButton;
            if (hover) Box(bar, 0, accent, .11f);
            Text(std::format(L"{}    /    {} 道光门",course,west_ ? westCount_ : 15),
                 {x+2,bar.top,bar.right-96,bar.bottom},22,hover ? accent : white,true);
            if (westCount_) {
                const float mid = MidY(bar);
                for (float sign : {-1.f,1.f}) {
                    const float cx=bar.right-46+sign*23;
                    Line(cx-sign*4,mid-8,cx+sign*4,mid,accent,1,2.5f);
                    Line(cx-sign*4,mid+8,cx+sign*4,mid,accent,1,2.5f);
                }
                Line(bar.right-46,mid-9,bar.right-46,mid+9,accent,.42f);
            }
            const float best = westCount_ ? (west_ ? westBest_ : eastBest_) : stats_.best;
            Text(L"个人最佳     "+timeText(best),{x+2,y-66,x+508,y-26},17,Mist);
        } else {
            const auto caption=stats_.active ? std::format(L"{}    /    已通过 {} 道光门",course,stats_.next) :
                                               std::format(L"自由飞行    /    {}",district_);
            Text(caption, {x+2,y-107,x+602,y-62},22,white,true);
            if (stats_.active)
                Text(L"个人最佳     "+timeText(stats_.best),{x+2,y-66,x+508,y-26},17,Mist);
        }
    }
    constexpr const wchar_t* launches[]={L"开始计时赛",L"自由飞行 · 鱼市夜街",L"空中巡游 · 霓虹夜祭",L"画面与声音",L"退出游戏"};
    constexpr const wchar_t* pauses[]={L"继续飞行",L"重新计时",L"自由飞行",L"画面与声音",L"返回主菜单"};
    constexpr const wchar_t* results[]={L"再飞一次",L"自由飞行",L"返回主菜单"};
    for(int i=0;i<Choices();++i) {
        auto b=Item(i);
        bool active=focus_==i;
        const auto c=active?ink:white;
        Box(b,0,active?accent:0x071122,active?1.f:.72f);
        Line(x,b.top,x,b.bottom,active?accent:0x9ec8dc,active?1.f:.50f,active?5.f:2.f);
        if(active) {
            Line(x+21,b.top+38,x+31,b.top+20,ink,1,4);
            Line(x+30,b.top+38,x+40,b.top+20,ink,1,4);
        }
        const wchar_t* label=home?launches[i]:result?results[i]:pauses[i];
        if (screen_==Screen::Pause) {
            if(i==1 && !stats_.active)
                label=west_ ? L"参加西岸长航线" : L"参加环港计时赛";
            if(i==2) label=stats_.active ? L"自由飞行 · 鱼市夜街" : L"返回鱼市夜街起点";
        }
        if (result && i==0 && westCount_ && (gamepad_ || west_!=completedWest_)) {
            if (west_==completedWest_) label=west_ ? L"再飞一次 · 西岸长航线" : L"再飞一次 · 环港计时赛";
            else label=west_ ? L"改飞西岸长航线" : L"改飞环港计时赛";
        }
        Text(label,{x+59,b.top,x+349,b.bottom},23,c,true);
        if(active) {
            float r=b.right-37,mid=MidY(b);
            Line(r-10,mid,r+8,mid,ink,1,2.25f);
            Line(r+1,mid-7,r+8,mid,ink,1,2.25f);
            Line(r+1,mid+7,r+8,mid,ink,1,2.25f);
        }
    }
    if(screen_==Screen::Pause) {
        DrawFlightGuide();
    } else if(gamepad_) {
        PadHints(x);
    } else {
        // The detailed flight map is available from Pause. Keep the
        // launcher and the podium limited to actions that work there.
        const float base=h_-82.f;
        auto note=[&](const wchar_t* text,float pos) {
            Text(text,{x+pos,base-21,x+pos+119,base+21},18,Ivory,true);
        };
        Keycap(L"↑",x,base,34);
        Keycap(L"↓",x+40,base,34);
        note(L"选择",88);
        float pos=167;
        if(westCount_ && focus_==0) {
            Keycap(L"←",x+pos,base,34);
            Keycap(L"→",x+pos+40,base,34);
            note(L"切换航线",pos+86);
            pos+=205;
        }
        Keycap(L"Enter",x+pos,base,72);
        note(L"确认",pos+86);
        if(!home) {
            Keycap(L"Esc",x+pos+150,base,55);
            note(L"主菜单",pos+215);
        }
    }
}

void InGameMenu::DrawSettings(const GameSettings& s, const TimeOfDay& clock) {
    const auto caps = caps_ ? *caps_ : RenderCapabilities{};
    const auto p = Panel(), v = View();
    const int selected = hover_ == Outside ? focus_ : hover_;
    for (int id : {BackButton, DefaultsButton}) {
        const auto r = Item(id);
        const bool on = selected == id;
        Box(r,8,on ? Gold : Edge,on ? 0.15f : 0.055f);
        Box(r,8,on ? Gold : Edge,on ? 0.6f : 0.16f,true);
        if (gamepad_ && id == BackButton) {
            PadKey(L"B",r.left+18,MidY(r));
            Text(L"返回",{r.left+32,r.top,r.right-5,r.bottom},14,on ? Gold : Mist,true,DWRITE_TEXT_ALIGNMENT_CENTER);
        } else {
            Text(id == BackButton ? L"← 返回" : L"恢复默认",r,14,on ? Gold : Mist,false,DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    }
    Text(L"画面与系统设置",{p.left+118,p.top+22,p.right-130,p.top+63},25,Ivory,true);
    Line(v.left,p.top+86,v.right,p.top+86,Gold,0.45f);
    target_->PushAxisAlignedClip(v,D2D1_ANTIALIAS_MODE_ALIASED);
    for (const int first : {0,static_cast<int>(Dxr)}) {
        const float top = Item(first).top - SectionHeight;
        const auto accent = first == 0 ? Aqua : Gold;
        Disc(v.left+9,top+18,3,accent,1);
        Text(first == 0 ? L"实时画面与光学" : L"高级引擎设置",{v.left+22,top,v.right,top+35},21,Ivory,true);
        Text(first == 0 ? L"立即在右侧画面生效" : L"标有「需重启」的设置将在下次启动时生效",
             {v.left+22,top+32,v.right,top+60},14,accent);
    }
    for (int i = 0; i < RowCount; ++i) {
        const auto r = Item(i);
        if (r.bottom < v.top || r.top > v.bottom) continue;
        const float y = MidY(r);
        if (selected == i || drag_ == i) {
            Box({r.left,r.top+2,r.right,r.bottom-2},8,Gold,0.072f);
            Box({r.left,r.top+16,r.left+2,r.bottom-16},1,Gold,0.85f);
        }
        Line(r.left+12,r.bottom-1,r.right-9,r.bottom-1,Edge,0.105f);
        Text(rows[i].label,{r.left+12,r.top+4,r.right-60,y+5},17,Ivory,true);
        const wchar_t* subtitle = rows[i].english;
        if (i == Vrs && !caps.vrsTier2Supported) subtitle = L"VRS Tier 2 (不可用)";
        if (i == Reflex && !caps.reflexSupported) subtitle = L"NVIDIA Reflex (不可用)";
        if (i == FrameGen && !caps.dlssFgSupported) subtitle = L"NVIDIA DLSS-FG (不可用)";
        Text(subtitle,{r.left+12,y+3,r.right-80,r.bottom-4},12,Slate);
        if (i >= Dxr && i <= Resolution) {
            const float end = r.right - 156;
            Rect badge{end-54,y-12,end,y+12};
            Box(badge,12,Gold,0.15f);
            Text(L"需重启",badge,12,Gold,false,DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        if (IsSlider(i)) {
            const auto* slider = rows[i].slider;
            const float val = slider ? s.*slider->field : clock.Hours();
            const float frac = slider ? (val-slider->low)/(slider->high-slider->low) : val/24;
            const auto t = Track(i);
            const float knob = std::lerp(t.left,t.right,frac);
            Box({t.left,y-2,t.right,y+2},2,Edge,0.20f);
            Box({t.left,y-2,knob,y+2},2,Gold,0.91f);
            Disc(knob,y,6,Gold,1);
            Disc(knob,y,2.4f,Ivory,1);
            std::wstring value;
            if (i == Ev) value = std::format(L"{:+.2f} EV",val);
            else if (i == Bloom) value = std::format(L"{:.2f}×",val);
            else if (i == Hour) value = std::format(L"{:.1f} h",val);
            else if (i == Aperture) value = std::format(L"{:.1f} px",val);
            else value = std::format(L"{:.2f}",val);
            Text(value,{t.right+4,r.top,r.right-10,r.bottom},14,Ivory,false,DWRITE_TEXT_ALIGNMENT_TRAILING);
        } else if (rows[i].toggle || i == PauseTime) {
            const bool on = i == PauseTime ? clock.Paused() : s.*rows[i].toggle;
            Rect toggle{r.right-57,y-11,r.right-12,y+11};
            Box(toggle,11,on ? Aqua : Edge,on ? 0.35f : 0.115f);
            Box(toggle,11,on ? Aqua : Edge,on ? 0.72f : 0.30f,true);
            Disc(on ? toggle.right-11 : toggle.left+11,y,7,on ? Aqua : Mist,1);
            Text(i == Fullscreen ? (on ? L"全屏" : L"窗口") : (on ? L"开" : L"关"),
                 {r.right-124,r.top,r.right-68,r.bottom},14,on ? Aqua : Mist,false,DWRITE_TEXT_ALIGNMENT_TRAILING);
        } else {
            Rect choice{r.right-(i == Upscale ? 176 : i == Resolution ? 145 : 126),y-16,r.right-10,y+16};
            Box(choice,8,Edge,0.065f);
            Box(choice,8,Edge,0.17f,true);
            std::wstring value = i == Resolution ? std::format(L"{}×{}",s.launchWidth,s.launchHeight)
                : i == Upscale ? upscaleLabels[static_cast<int>(s.upscaler)]
                : i == Quality ? qualityLabels[static_cast<int>(s.upscaleQuality)]
                : i == Reflex ? reflexLabels[static_cast<int>(s.reflexMode)]
                : i == Weather ? weatherLabels[static_cast<int>(s.weather)]
                : i == Dof ? dofLabels[static_cast<int>(s.dofMode)] : hdrLabels[static_cast<int>(s.hdrMode)];
            if (i == Upscale && ResolveUpscaler(s.upscaler, caps) != s.upscaler)
                value += caps.fsr3Supported ? L" (回退 FSR 3.1)" : L" (回退 TAAU)";
            if (i == Quality && ResolveUpscaler(s.upscaler, caps) == UpscalerMode::Dlss &&
                s.upscaleQuality == UpscaleQuality::NativeAA) value = L"DLAA / 原生";
            if (i == Reflex && caps.dlssFgActive && s.reflexMode == ReflexMode::Off) value = L"开 (FG 必选)";
            Text(value,{choice.left+4,choice.top,choice.right-18,choice.bottom},14,Ivory,false,DWRITE_TEXT_ALIGNMENT_CENTER);
            Text(L"›",{choice.right-18,choice.top,choice.right-4,choice.bottom},16,Gold);
        }
    }
    target_->PopAxisAlignedClip();
    const float viewHeight = v.bottom - v.top;
    const float thumb = viewHeight * viewHeight / (static_cast<int>(RowCount)*RowHeight + 2*SectionHeight);
    if (MaxScroll() > 0 && viewHeight > 0) {
        const float y = v.top + (viewHeight-thumb) * scroll_/MaxScroll();
        Box({v.right-3,v.top,v.right,v.bottom},1.5f,Edge,0.085f);
        Box({v.right-3,y,v.right,y+thumb},1.5f,Edge,0.46f);
    }
    if (!pending_.empty() || saveFailed_) {
        Rect banner{v.left,p.bottom-96,v.right,p.bottom-16};
        Box(banner,9,0xeb8c2a,0.22f);
        Box(banner,9,0xf5b256,0.83f,true);
        const float x = banner.left + 16;
        std::wstring labels;
        for (const auto& label : pending_) {
            if (!labels.empty()) labels += L"、";
            labels += label;
        }
        const float cy = banner.top + 25;
        Line(x,cy+7,x+8,cy-7,Gold,1,1.5f);
        Line(x+8,cy-7,x+16,cy+7,Gold,1,1.5f);
        Line(x+16,cy+7,x,cy+7,Gold,1,1.5f);
        Line(x+8,cy-2,x+8,cy+1,Gold,1,1.5f);
        Disc(x+8,cy+4,1,Gold,1);
        Text(saveFailed_ ? L"设置保存失败" : std::format(L"有 {} 项更改已保存，重进游戏后生效",pending_.size()),
             {x+26,banner.top+6,banner.right-10,banner.top+43},17,Gold,true);
        Text(saveFailed_ ? L"请检查 settings.ini 的写入权限" : labels,
             {x,banner.top+40,banner.right-8,banner.bottom-7},13,Ivory);
    } else {
        Line(v.left,p.bottom-42,v.right,p.bottom-42,Edge,0.13f);
        if (gamepad_) {
            const float y=p.bottom-24;
            Text(L"↑ ↓  选择     ← →  调节",{v.left+4,y-17,v.left+176,y+17},15,Mist,true);
            PadKey(L"A",v.left+212,y);
            Text(L"确认",{v.left+231,y-17,v.left+277,y+17},15,Ivory,true);
            PadKey(L"B",v.left+313,y);
            Text(L"返回",{v.left+332,y-17,v.right,y+17},15,Ivory,true);
        } else {
            Text(L"↑↓  选择     ·     ←→  调节     ·     Esc  返回",{v.left+4,p.bottom-41,v.right,p.bottom-6},13,Slate);
        }
    }
}

void InGameMenu::Paint(const GameSettings& settings, const TimeOfDay& clock, bool, bool, bool) {
    if (!target_) CreateSurface();
    target_->BeginDraw();
    target_->SetTransform(D2D1::Matrix3x2F::Scale(scale_,scale_));
    target_->Clear(Color(0,0));
    auto p = Panel();
    target_->FillRectangle({0,0,w_,h_},shade_.Get());
    if(screen_!=Screen::Settings) {
        DrawLaunch();
        CheckHr(target_->EndDraw(),"Paint launch overlay");
        return;
    }
    Box({p.left+3,p.top+5,p.right+3,p.bottom+5},18,0x060b17,0.22f);
    target_->FillRoundedRectangle(D2D1::RoundedRect(p,18,18),glass_.Get());
    Box(p,18,Edge,0.18f,true);
    DrawSettings(settings,clock);
    CheckHr(target_->EndDraw(), "Paint menu bitmap");
}

UiOverlayFrame InGameMenu::Frame(const GameSettings& settings, const TimeOfDay& clock, bool dxr, bool hdr,
                                 float wallSeconds, bool fixedStep) {
    lock_.Reset(); // The previous Render copied all rows into its own fenced upload buffer.
    if (!IsOpen()) return {};
    RefreshPending(settings);
    fpsTime_ += wallSeconds;
    ++fpsFrames_;
    if (fps_ == 0 || fpsTime_ >= 0.5f) {
        const int fps = static_cast<int>(std::round(fpsFrames_ / std::max(fpsTime_,0.001f)));

        fps_ = fps;
        fpsTime_ = 0;
        fpsFrames_ = 0;
    }
    const int tenths = static_cast<int>(std::round(clock.Hours()*10));
    if (screen_ == Screen::Settings && tenths != clockTenths_ && Item(Hour).top < View().bottom &&
        Item(Hour).bottom > View().top) dirty_ = true;
    clockTenths_ = tenths;
    UiOverlayFrame frame{nullptr,width_,height_,0,true,dirty_};
    if (!dirty_) return frame;
    Paint(settings,clock,dxr,hdr,fixedStep);
    CheckHr(bitmap_->Lock(nullptr,WICBitmapLockRead,&lock_), "Lock painted UI pixels");
    BYTE* pixels{};
    UINT bytes{};
    CheckHr(lock_->GetDataPointer(&bytes,&pixels), "Read menu pixels");
    CheckHr(lock_->GetStride(&frame.rowPitch), "Read menu stride");
    frame.bgraPremul = pixels;
    dirty_ = false;
    return frame;
}
}
