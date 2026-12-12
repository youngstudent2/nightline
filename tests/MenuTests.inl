#pragma once

#include "../src/ui/InGameMenu.h"
#include <iostream>
#include <stdexcept>

// Exercise the public, in-process input and software overlay paths. No HWND,
// desktop clicks, hardware controller, GPU or settings file is needed.
inline void TestNightlineMenu() {
    using namespace ww;
    using Screen = InGameMenu::Screen;
    using Action = InGameMenu::Action;
    const auto check = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(std::string("Nightline menu: ") + message);
    };
    struct Apartment {
        HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(init)) CoUninitialize(); }
    } apartment;
    check(SUCCEEDED(apartment.init) || apartment.init == RPC_E_CHANGED_MODE, "initialize WIC apartment");

    GameSettings settings;
    TimeOfDay clock(22.5f);
    clock.SetPaused(true);
    InGameMenu menu(settings);
    Input input;
    input.HandleMessage(nullptr, WM_SETFOCUS, 0, 0);
    input.SetUiMode(true);
    menu.Resize(1920, 1080);
    constexpr float dt = 1.f / 60;
    auto update = [&] { return menu.Update(input, settings, clock, dt); };
    auto key = [&](UINT k, bool quit = false) {
        input.BeginFrame();
        input.HandleMessage(nullptr, WM_KEYDOWN, k, 0);
        input.HandleMessage(nullptr, WM_KEYUP, k, 0);
        check(update() == quit, "unexpected quit state");
    };
    auto click = [&](int x, int y) {
        input.BeginFrame();
        input.HandleMessage(nullptr, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
        input.HandleMessage(nullptr, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
        check(!update(), "unexpected mouse quit");
    };
    auto expect = [&](Action action) {
        check(menu.ConsumeAction() == action && menu.ConsumeAction() == Action::None, "one-shot action");
    };
    auto paint = [&] {
        auto frame = menu.Frame(settings, clock, true, false, dt, true);
        check(frame.visible && frame.dirty && frame.bgraPremul && frame.rowPitch >= 4 * frame.width,
              "WIC overlay produced a valid frame");
        return frame;
    };

    menu.Show(Screen::Home);
    check(menu.InHangar(), "home in hangar");
    check(paint().width == 1920, "home width");
    check(!menu.Frame(settings, clock, true, false, dt, true).dirty, "reuse unchanged menu bitmap");
    // Compare a small strip of the actual WIC image, independent of locale or
    // typeface. The PB displayed here must belong to the highlighted route.
    auto bestStrip = [&] {
        const auto frame=paint();
        const auto* pixels=reinterpret_cast<const unsigned char*>(frame.bgraPremul);
        std::uint64_t hash=14695981039346656037ull;
        for (int y=433; y<462; ++y)
            for (int x=124*4; x<450*4; ++x)
                hash=(hash ^ pixels[y*frame.rowPitch+x])*1099511628211ull;
        return hash;
    };
    key(VK_RIGHT);
    check(!menu.West(), "single-course menu ignores route keys");
    menu.Courses(false, 31, 25.2f, 70.6f);
    const auto east=bestStrip();
    key('D');
    check(menu.West() && bestStrip()!=east, "D previews west and shows its separate best");
    key(VK_LEFT);
    check(!menu.West() && bestStrip()==east, "left arrow previews harbor");
    key(VK_DOWN);
    key('A');
    check(!menu.West(), "route adjustment limited to race row");
    click(516,406); // Course selector right chevron.
    check(menu.West() && menu.InHangar(), "mouse selects a course without launching");
    expect(Action::None);
    key(VK_RETURN);
    expect(Action::Race);
    menu.Back();
    key(VK_RIGHT);
    key(VK_DOWN);
    key(VK_RETURN);
    check(menu.West(), "pause restart keeps selected track");
    expect(Action::Race);
    menu.Show(Screen::Results);
    key(VK_RETURN);
    check(menu.West(), "results retry keeps selected track");
    expect(Action::Race);
    menu.Show(Screen::Home);
    click(180,405); // Entire caption is clickable.
    check(!menu.West() && bestStrip()==east, "mouse caption reselects harbor");
    menu.BestTimes(20.f,69.f);
    check(bestStrip()!=east, "best times refresh their displayed value");
    menu.BestTimes(20.f,69.f);
    check(!menu.Frame(settings,clock,true,false,dt,true).dirty, "unchanged records reuse overlay");
    input.BeginFrame();
    input.HandleMessage(nullptr, WM_SYSKEYDOWN, VK_RETURN, 1LL << 29);
    input.HandleMessage(nullptr, WM_SYSKEYUP, VK_RETURN, 0);
    check(input.FullscreenPressed() && !update() && menu.InHangar(), "Alt+Enter must not launch a race");
    expect(Action::None);
    key(VK_RETURN);
    expect(Action::Race);
    check(!menu.IsOpen() && !menu.Frame(settings, clock, true, false, dt, true).visible, "race hides menu");

    menu.Back();
    check(menu.IsOpen() && !menu.InHangar(), "pause flight");
    key(VK_RETURN);
    expect(Action::None);
    check(!menu.IsOpen(), "resume without restarting");
    menu.Back();
    key('S');
    key(VK_SPACE);
    expect(Action::Race);
    menu.Back();
    key(VK_UP);
    key(VK_RETURN);
    expect(Action::Home);
    key(VK_DOWN);
    key(VK_RETURN);
    expect(Action::Explore);

    menu.Back();
    key(VK_UP);
    key(VK_UP);
    key(VK_RETURN);
    key(VK_RETURN);
    check(!settings.autoExposure && !menu.InHangar(), "settings entered from pause");
    key(VK_BACK);
    key('W');
    key(VK_RETURN);
    expect(Action::Explore); // Focus returned to the pause menu's settings row.

    NeonRace result;
    result.finished = result.newBest = true;
    result.next = 15;
    result.perfectCount = 12;
    result.elapsed = result.best = 63.25f;
    result.penalty = 2;
    menu.Stats(result);
    menu.Show(Screen::Results);
    paint();
    menu.SetGamepad(true);
    paint(); // Device hint change invalidates the cached overlay.
    menu.SetGamepad(false);
    key(VK_RETURN);
    expect(Action::Race);
    menu.Show(Screen::Results);
    key('S');
    key(VK_RETURN);
    expect(Action::Explore);
    menu.Show(Screen::Results);
    key(VK_BACK);
    expect(Action::Home);

    click(1800, 540);
    check(menu.InHangar(), "ignore clicks outside menu");
    click(230, 655); // Home > festival.
    expect(Action::Parade);
    menu.Show(Screen::Home);
    click(230, 724); // Home > Graphics & sound at 1920x1080.
    check(menu.InHangar(), "home settings retain hangar backdrop");
    paint();
    click(120, 243); // Automatic exposure.
    check(settings.autoExposure, "click toggles settings");
    input.BeginFrame();
    input.HandleMessage(nullptr, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(480, 690));
    check(!update(), "start EV drag");
    input.BeginFrame();
    input.HandleMessage(nullptr, WM_LBUTTONUP, 0, MAKELPARAM(850, 690));
    check(!update() && settings.exposureEvBias == OpticalSliders[0].high, "clamp drag beyond track");
    key(VK_LEFT);
    check(settings.exposureEvBias > 1.44f && settings.exposureEvBias < 1.46f, "slider keyboard step");
    // A held navigation key should move once, wait, then repeat.
    input.BeginFrame();
    input.HandleMessage(nullptr, WM_KEYDOWN, VK_DOWN, 0);
    check(!update(), "begin held navigation");
    for (int i = 0; i < 22; ++i) {
        input.BeginFrame();
        check(!update(), "repeat held navigation");
    }
    input.HandleMessage(nullptr, WM_KEYUP, VK_DOWN, 0);
    for (int i = 0; i < 7; ++i) key(VK_DOWN);
    key('D');
    check(settings.weather == WeatherMode::Storm, "weather cycle from rain");
    key(VK_DOWN);
    key('A');
    check(clock.Hours() == 22.f, "time slider");
    key(VK_DOWN);
    key(VK_SPACE);
    check(!clock.Paused(), "time toggle");
    key(VK_DOWN);
    key(VK_RETURN);
    check(!settings.showHud, "HUD toggle");
    for (int i = 0; i < 8; ++i) key(VK_DOWN);
    key(VK_RETURN);
    check(settings.muteAudio && PendingRestartLabels({}, settings).empty(), "live mute without restart banner");
    paint();
    menu.SaveFailed(true);
    paint();
    menu.SaveFailed(false);
    paint();
    click(690, 68);
    check(settings == GameSettings{} && clock.Hours() == 22.5f && clock.Paused(), "restore defaults");
    click(80, 66);
    key(VK_UP);
    key(VK_UP);
    key(VK_RETURN);
    expect(Action::Explore);

    menu.Resize(1280, 720);
    menu.Courses(true, 31, 20.f, 69.f);
    menu.Show(Screen::Home);
    check(menu.West() && paint().height == 720, "initial west choice and resized overlay");
    click(332, 266);
    check(!menu.West() && menu.InHangar(), "left chevron at 720p");
    expect(Action::None);
    click(170, 390); // Second row at 720p.
    expect(Action::Explore);
    // Mouse return from Results leaves the stationary cursor over the
    // settings row on Home. It must not steal the next keyboard command.
    menu.Show(Screen::Results);
    click(170, 445);
    expect(Action::Home);
    key(VK_BACK);
    check(menu.InHangar(), "back on home focuses quit without leaving");
    key(VK_RETURN, true);
    expect(Action::None);
    std::cout << "Nightline menu keyboard, mouse, results, settings and WIC overlay passed.\n";
}
