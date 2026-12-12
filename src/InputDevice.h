#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bitset>

// Ввод через RawInput: клавиатура и мышь.
class InputDevice
{
public:
    enum MouseButton { Left = 0, Right = 1, Middle = 2 };

    void RegisterRawInput(HWND hwnd);
    void HandleRawInput(LPARAM lparam);

    bool IsKeyDown(UINT vk) const { return vk < 256 && m_cur[vk]; }
    bool WasPressed(UINT vk) const { return vk < 256 && m_cur[vk] && !m_prev[vk]; }
    bool IsMouseDown(MouseButton b) const { return m_mouse[b]; }

    int MouseDX() const { return m_dx; }
    int MouseDY() const { return m_dy; }
    int MouseWheel() const { return m_wheel; }

    // Вызывать в конце каждого кадра
    void EndFrame();
    void Reset();

private:
    std::bitset<256> m_cur, m_prev;
    std::bitset<3> m_mouse;
    int m_dx = 0, m_dy = 0, m_wheel = 0;
};
