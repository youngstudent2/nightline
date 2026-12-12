#include "Window.h"
#include "Input.h"
#include "Types.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace ww {
namespace {
constexpr wchar_t WindowClass[] = L"WindwardWitchWindow";
constexpr DWORD WindowStyle = WS_OVERLAPPEDWINDOW;
constexpr DWORD BorderlessStyle = WS_POPUP | WS_VISIBLE;

void CheckWindow(BOOL result, const char* operation) {
    if (!result) CheckHr(HRESULT_FROM_WIN32(GetLastError()), operation);
}
}

Window::Window(Input& input, unsigned width, unsigned height, bool borderless, bool hidden)
    : input_(input), windowedStyle_(borderless ? BorderlessStyle : WindowStyle) {
    const HINSTANCE instance = GetModuleHandle(nullptr);
    WNDCLASSEXW definition{};
    definition.cbSize = sizeof(definition);
    definition.lpfnWndProc = WndProc;
    definition.hInstance = instance;
    definition.hCursor = LoadCursor(nullptr, IDC_ARROW);
    definition.lpszClassName = WindowClass;
    if (!RegisterClassExW(&definition) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        CheckHr(HRESULT_FROM_WIN32(GetLastError()), "RegisterClassExW");
    }

    RECT area{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    if (!borderless) {
        CheckWindow(AdjustWindowRectExForDpi(&area, windowedStyle_, FALSE, 0, GetDpiForSystem()),
                    "AdjustWindowRectExForDpi");
    }
    const int origin = borderless ? 0 : CW_USEDEFAULT;
    handle_ = CreateWindowExW(0, WindowClass, L"夜航线   /   NIGHTLINE", windowedStyle_, origin,
                              origin, area.right - area.left, area.bottom - area.top,
                              nullptr, nullptr, instance, this);
    if (!handle_) CheckHr(HRESULT_FROM_WIN32(GetLastError()), "CreateWindowExW");
    const RAWINPUTDEVICE mouse{0x01, 0x02, 0, handle_};
    if (!RegisterRawInputDevices(&mouse, 1, sizeof(mouse))) {
        const HRESULT error = HRESULT_FROM_WIN32(GetLastError());
        DestroyWindow(handle_);
        handle_ = nullptr;
        CheckHr(error, "RegisterRawInputDevices");
    }
    if (!hidden) ShowWindow(handle_, SW_SHOW);
    else {
        // A hidden window does not receive an initial WM_SIZE on all builds.
        // Keep the swap-chain smoke test out of the minimize wait loop.
        RECT client{};
        CheckWindow(GetClientRect(handle_, &client),"GetClientRect");
        width_=static_cast<unsigned>(client.right);
        height_=static_cast<unsigned>(client.bottom);
    }
}

Window::~Window() {
    if (handle_) {
        input_.ReleaseMouse(handle_);
        DestroyWindow(handle_);
    }
}

bool Window::PumpMessages() const {
    MSG message{};
    while (PeekMessage(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) return false;
        TranslateMessage(&message);
        DispatchMessage(&message);
    }
    return !closing_;
}

void Window::ShowLoading(float fraction, std::wstring_view stage) {
    const float clamped = std::clamp(fraction, 0.0f, 1.0f);
    const bool changed = !loading_ || std::abs(clamped - loadingFraction_) >= 0.002f || stage != loadingStage_;
    loading_ = true;
    loadingFraction_ = clamped;
    if (stage != loadingStage_) loadingStage_.assign(stage);
    if (changed && handle_) InvalidateRect(handle_, nullptr, FALSE);
}

void Window::EndLoading() {
    if (!loading_) return;
    loading_ = false;
    if (handle_) ValidateRect(handle_, nullptr);
}

void Window::Hide() {
    if (handle_) ShowWindow(handle_, SW_HIDE);
}

void Window::PaintLoading(HWND window) const {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(window, &ps);
    RECT client{};
    GetClientRect(window, &client);
    const int w = std::max(1, static_cast<int>(client.right - client.left));
    const int h = std::max(1, static_cast<int>(client.bottom - client.top));

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    constexpr int Bands = 64;
    for (int i = 0; i < Bands; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(Bands);
        const int r = static_cast<int>(std::lround(14.0f + (31.0f - 14.0f) * t));
        const int g = static_cast<int>(std::lround(27.0f + (58.0f - 27.0f) * t));
        const int b = static_cast<int>(std::lround(51.0f + (95.0f - 51.0f) * t));
        RECT band{0, (i * h) / Bands, w, ((i + 1) * h) / Bands};
        HBRUSH brush = CreateSolidBrush(RGB(r, g, b));
        FillRect(mem, &band, brush);
        DeleteObject(brush);
    }

    SetBkMode(mem, TRANSPARENT);

    const int titleFontH = std::max(16, (h * 6) / 100);
    HFONT titleFont = CreateFontW(-titleFontH, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI Semibold");
    HGDIOBJ oldFont = SelectObject(mem, titleFont);
    SetTextColor(mem, RGB(234, 242, 255));
    const int titleCenterY = (h * 40) / 100;
    RECT titleRc{0, titleCenterY - titleFontH, w, titleCenterY + titleFontH};
    DrawTextW(mem, L"N I G H T L I N E", -1, &titleRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    const int barW = std::max(80, (w * 46) / 100);
    const int barH = std::max(8, (h * 11) / 1000);
    const int barLeft = (w - barW) / 2;
    const int barTop = (h * 56) / 100 - barH / 2;
    const int barRight = barLeft + barW;
    const int barBottom = barTop + barH;

    HGDIOBJ oldPen = SelectObject(mem, GetStockObject(NULL_PEN));
    HBRUSH trackBrush = CreateSolidBrush(RGB(43, 68, 102));
    HGDIOBJ oldBrush = SelectObject(mem, trackBrush);
    RoundRect(mem, barLeft, barTop, barRight + 1, barBottom + 1, barH, barH);

    const int fillW = static_cast<int>(std::lround(static_cast<float>(barW) * std::clamp(loadingFraction_, 0.0f, 1.0f)));
    if (fillW > 0) {
        HBRUSH fillBrush = CreateSolidBrush(RGB(92, 249, 223));
        SelectObject(mem, fillBrush);
        const int radius = std::min(barH, std::max(2, fillW));
        RoundRect(mem, barLeft, barTop, barLeft + fillW + 1, barBottom + 1, radius, radius);
        SelectObject(mem, trackBrush);
        DeleteObject(fillBrush);
    }
    SelectObject(mem, oldBrush);
    SelectObject(mem, oldPen);
    DeleteObject(trackBrush);

    const int statusFontH = std::max(12, (h * 24) / 1000);
    HFONT statusFont = CreateFontW(-statusFontH, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
    SelectObject(mem, statusFont);
    SetTextColor(mem, RGB(184, 199, 221));
    const int pct = static_cast<int>(std::lround(std::clamp(loadingFraction_, 0.0f, 1.0f) * 100.0f));
    const std::wstring label = loadingStage_.empty()
        ? std::format(L"{}%", pct)
        : std::format(L"{}  {}%", loadingStage_, pct);
    RECT statusRc{0, barBottom + std::max(12, h / 50), w, barBottom + std::max(12, h / 50) + statusFontH * 2};
    DrawTextW(mem, label.c_str(), -1, &statusRc, DT_CENTER | DT_TOP | DT_SINGLELINE);

    SelectObject(mem, oldFont);
    DeleteObject(titleFont);
    DeleteObject(statusFont);

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(window, &ps);
}

void Window::ToggleFullscreen() {
    if (!fullscreen_) {
        MONITORINFO monitor{sizeof(MONITORINFO)};
        CheckWindow(GetWindowPlacement(handle_, &windowedPlacement_), "GetWindowPlacement");
        CheckWindow(GetMonitorInfoW(MonitorFromWindow(handle_, MONITOR_DEFAULTTONEAREST), &monitor),
                    "GetMonitorInfoW");
        fullscreen_ = true;
        SetWindowLongPtrW(handle_, GWL_STYLE, BorderlessStyle);
        const RECT area = monitor.rcMonitor;
        CheckWindow(SetWindowPos(handle_, HWND_TOP, area.left, area.top, area.right - area.left,
                                 area.bottom - area.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER),
                    "SetWindowPos (borderless)");
    } else {
        fullscreen_ = false;
        SetWindowLongPtrW(handle_, GWL_STYLE, windowedStyle_ | WS_VISIBLE);
        CheckWindow(SetWindowPlacement(handle_, &windowedPlacement_), "SetWindowPlacement");
        CheckWindow(SetWindowPos(handle_, nullptr, 0, 0, 0, 0,
                                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                                 SWP_NOOWNERZORDER), "SetWindowPos (windowed)");
    }
}

LRESULT CALLBACK Window::WndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->OnMessage(window, message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT Window::OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    input_.HandleMessage(window, message, wParam, lParam);
    switch (message) {
    case WM_CLOSE:
        // Keep the HWND alive until the renderer has drained and released the swap chain.
        RequestClose();
        return 0;
    case WM_SIZE:
        width_ = wParam == SIZE_MINIMIZED ? 0 : LOWORD(lParam);
        height_ = wParam == SIZE_MINIMIZED ? 0 : HIWORD(lParam);
        if (Minimized()) input_.ReleaseMouse(window);
        else input_.UpdateMouseClip(window);
        return 0;
    case WM_MOVE:
        if (!Minimized()) input_.UpdateMouseClip(window);
        return 0;
    case WM_DPICHANGED: {
        if (fullscreen_ || windowedStyle_ == BorderlessStyle) return 0;
        const auto* area = reinterpret_cast<const RECT*>(lParam);
        SetWindowPos(window, nullptr, area->left, area->top, area->right - area->left,
                     area->bottom - area->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_SETCURSOR:
        // Let Windows manage resize handles, title bars and other windows.
        if (reinterpret_cast<HWND>(wParam) == window && LOWORD(lParam) == HTCLIENT &&
            input_.HideClientCursor()) {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
        if (wParam == VK_RETURN) return 0;
        break;
    case WM_PAINT:
        if (loading_) {
            PaintLoading(window);
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}
