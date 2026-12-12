#include "InputDevice.h"
#include <vector>

void InputDevice::RegisterRawInput(HWND hwnd)
{
    RAWINPUTDEVICE rid[2] = {};
    rid[0].usUsagePage = 0x01; // generic desktop
    rid[0].usUsage = 0x02;     // mouse
    rid[0].dwFlags = 0;
    rid[0].hwndTarget = hwnd;
    rid[1].usUsagePage = 0x01;
    rid[1].usUsage = 0x06;     // keyboard
    rid[1].dwFlags = 0;
    rid[1].hwndTarget = hwnd;
    RegisterRawInputDevices(rid, 2, sizeof(RAWINPUTDEVICE));
}

void InputDevice::HandleRawInput(LPARAM lparam)
{
    UINT size = 0;
    GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
    if (size == 0) return;

    std::vector<BYTE> buf(size);
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, buf.data(), &size,
                        sizeof(RAWINPUTHEADER)) != size)
    {
        OutputDebugString(L"GetRawInputData does not return correct size !\n");
        return;
    }

    const RAWINPUT* raw = reinterpret_cast<const RAWINPUT*>(buf.data());
    if (raw->header.dwType == RIM_TYPEKEYBOARD)
    {
        const RAWKEYBOARD& k = raw->data.keyboard;
        if (k.VKey < 256)
            m_cur[k.VKey] = !(k.Flags & RI_KEY_BREAK);
    }
    else if (raw->header.dwType == RIM_TYPEMOUSE)
    {
        const RAWMOUSE& m = raw->data.mouse;
        if (m.usFlags & MOUSE_MOVE_ABSOLUTE) { /* игнорируем абсолютные устройства */ }
        else { m_dx += m.lLastX; m_dy += m.lLastY; }

        USHORT f = m.usButtonFlags;
        if (f & RI_MOUSE_LEFT_BUTTON_DOWN)   m_mouse[Left] = true;
        if (f & RI_MOUSE_LEFT_BUTTON_UP)     m_mouse[Left] = false;
        if (f & RI_MOUSE_RIGHT_BUTTON_DOWN)  m_mouse[Right] = true;
        if (f & RI_MOUSE_RIGHT_BUTTON_UP)    m_mouse[Right] = false;
        if (f & RI_MOUSE_MIDDLE_BUTTON_DOWN) m_mouse[Middle] = true;
        if (f & RI_MOUSE_MIDDLE_BUTTON_UP)   m_mouse[Middle] = false;
        if (f & RI_MOUSE_WHEEL)
            m_wheel += static_cast<short>(m.usButtonData) / WHEEL_DELTA;
    }
}

void InputDevice::EndFrame()
{
    m_prev = m_cur;
    m_dx = m_dy = m_wheel = 0;
}

void InputDevice::Reset()
{
    m_cur.reset();
    m_prev.reset();
    m_mouse.reset();
    m_dx = m_dy = m_wheel = 0;
}
