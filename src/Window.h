#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <functional>
#include <string>
#include "InputDevice.h"

// Класс окна: инкапсулирует регистрацию класса, создание, оконную процедуру и цикл сообщений.
class Window
{
public:
    bool Init(HINSTANCE hInstance, int clientWidth, int clientHeight,
              const std::wstring& title, int nShowCmd);

    // Обрабатывает все сообщения из очереди. false - получен WM_QUIT.
    bool ProcessMessages();

    HWND Handle() const { return m_hWnd; }
    int Width() const { return m_width; }
    int Height() const { return m_height; }
    InputDevice& Input() { return m_input; }
    void SetTitle(const std::wstring& t) { SetWindowText(m_hWnd, t.c_str()); }

    // Колбэки (опциональные)
    std::function<void(int, int, UINT)> OnResize;  // width, height, SIZE_* тип
    std::function<void(bool)> OnActivate;          // true - окно активно

private:
    static LRESULT CALLBACK WndProcStatic(HWND, UINT, WPARAM, LPARAM);
    LRESULT WndProc(HWND, UINT, WPARAM, LPARAM);

    HWND m_hWnd = nullptr;
    int m_width = 0, m_height = 0;
    bool m_resizing = false;
    bool m_quit = false;
    InputDevice m_input;
};
