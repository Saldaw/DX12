#include "Window.h"

static const wchar_t* kClassName = L"MyWindowClass";

bool Window::Init(HINSTANCE hInstance, int clientWidth, int clientHeight,
                  const std::wstring& title, int nShowCmd)
{
    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProcStatic;
    wc.cbClsExtra = 0;
    wc.cbWndExtra = 0;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIcon(nullptr, IDI_WINLOGO);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszMenuName = nullptr;
    wc.lpszClassName = kClassName;
    wc.hIconSm = wc.hIcon;
    if (!RegisterClassEx(&wc))
    {
        MessageBox(nullptr, L"RegisterClassEx failed", L"Error", MB_OK);
        return false;
    }

    m_width = clientWidth;
    m_height = clientHeight;

    // Размер окна под нужную клиентскую область
    RECT r = { 0, 0, clientWidth, clientHeight };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);

    m_hWnd = CreateWindowEx(
        WS_EX_APPWINDOW, kClassName, title.c_str(), WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
        nullptr, nullptr, hInstance, this);
    if (!m_hWnd)
    {
        MessageBox(nullptr, L"CreateWindowEx failed", L"Error", MB_OK);
        return false;
    }

    ShowWindow(m_hWnd, nShowCmd);
    UpdateWindow(m_hWnd);
    SetForegroundWindow(m_hWnd);
    SetFocus(m_hWnd);

    m_input.RegisterRawInput(m_hWnd);
    return true;
}

bool Window::ProcessMessages()
{
    MSG msg = {};
    while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
    {
        if (msg.message == WM_QUIT)
            m_quit = true;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return !m_quit;
}

LRESULT CALLBACK Window::WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_CREATE)
    {
        const auto* cs = reinterpret_cast<CREATESTRUCT*>(lp);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    Window* self = reinterpret_cast<Window*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    if (self)
        return self->WndProc(hwnd, msg, wp, lp);
    return DefWindowProc(hwnd, msg, wp, lp);
}

LRESULT Window::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_ACTIVATE:
    {
        bool active = LOWORD(wp) != WA_INACTIVE;
        if (!active) m_input.Reset();
        if (OnActivate) OnActivate(active);
        return 0;
    }
    case WM_SIZE:
    {
        m_width = LOWORD(lp);
        m_height = HIWORD(lp);
        // Во время перетаскивания границы ресайзим только по WM_EXITSIZEMOVE
        if (wp == SIZE_MINIMIZED || wp == SIZE_MAXIMIZED || wp == SIZE_RESTORED)
        {
            if (!m_resizing || wp == SIZE_MINIMIZED)
                if (OnResize) OnResize(m_width, m_height, (UINT)wp);
        }
        return 0;
    }
    case WM_ENTERSIZEMOVE:
        m_resizing = true;
        return 0;
    case WM_EXITSIZEMOVE:
    {
        m_resizing = false;
        RECT rc;
        GetClientRect(hwnd, &rc);
        m_width = rc.right - rc.left;
        m_height = rc.bottom - rc.top;
        if (OnResize) OnResize(m_width, m_height, SIZE_RESTORED);
        return 0;
    }
    case WM_GETMINMAXINFO:
    {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
        mmi->ptMinTrackSize.x = 200;
        mmi->ptMinTrackSize.y = 200;
        return 0;
    }
    case WM_INPUT:
        m_input.HandleRawInput(lp);
        return DefWindowProc(hwnd, msg, wp, lp);
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            PostQuitMessage(0);
        return 0;
    case WM_CLOSE:
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProc(hwnd, msg, wp, lp);
    }
}
