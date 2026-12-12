#pragma once
#include <Windows.h>
#include <string>
#include <string_view>

namespace ww {
class Input;

class Window {
public:
    Window(Input& input, unsigned width, unsigned height, bool borderless = false, bool hidden = false);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    [[nodiscard]] bool PumpMessages() const;
    void ShowLoading(float fraction, std::wstring_view stage);
    void EndLoading();
    void Hide();
    void ToggleFullscreen();
    bool IsFullscreen() const { return fullscreen_; }
    void RequestClose() { closing_ = true; }
    [[nodiscard]] HWND Handle() const { return handle_; }
    [[nodiscard]] unsigned Width() const { return width_; }
    [[nodiscard]] unsigned Height() const { return height_; }
    [[nodiscard]] bool Minimized() const { return width_ == 0 || height_ == 0; }
    [[nodiscard]] bool Closing() const { return closing_; }

private:
    static LRESULT CALLBACK WndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void PaintLoading(HWND window) const;
    Input& input_;
    HWND handle_ = nullptr;
    unsigned width_ = 0, height_ = 0;
    DWORD windowedStyle_;
    bool fullscreen_ = false, closing_ = false, loading_ = false;
    float loadingFraction_ = 0.0f;
    std::wstring loadingStage_;
    WINDOWPLACEMENT windowedPlacement_{sizeof(WINDOWPLACEMENT)};
};
}
