#include "Win32Platform.h"
#include "core/Logger.h"
#include "core/Events.h"
#include "FaluEngine/EventBus.h"
#include "FaluEngine/ImGuiLayer.h"
#include "FaluEngine/InputManager.h"

#include <shellapi.h>
#include <windowsx.h>

namespace FaluEngine {

    static void enableDpiAwareness()
    {
        static bool done = false;
        if (done) return;
        done = true;

        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        using SetCtxFn = BOOL(WINAPI*)(HANDLE);
        auto setCtx = user32
            ? reinterpret_cast<SetCtxFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"))
            : nullptr;

        if (setCtx && setCtx(reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4)))) return;
        SetProcessDPIAware();
    }

bool Win32Window::create(const Desc& desc) {
    enableDpiAwareness();
    m_width  = desc.width;
    m_height = desc.height;

    HINSTANCE hInstance = GetModuleHandle(nullptr);

    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = wndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"FaluEngineWnd";
    RegisterClassExW(&wc);

    // リサイズやビルド設定の値に対応したウィンドウ設定
    DWORD style = WS_OVERLAPPEDWINDOW;
    if (!desc.resizable) style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);

    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    const HMONITOR monitor = MonitorFromPoint(POINT{ 0,0 }, MONITOR_DEFAULTTOPRIMARY);
    const bool haveMonitor = GetMonitorInfoW(monitor, &mi) != 0;

    int x = CW_USEDEFAULT, y = CW_USEDEFAULT, w = 0, h = 0;
    if (desc.borderless && haveMonitor)
    {
        style = WS_POPUP;
        x = mi.rcMonitor.left;
        y = mi.rcMonitor.top;
        w = mi.rcMonitor.right - mi.rcMonitor.left;
        h = mi.rcMonitor.bottom - mi.rcMonitor.top;
    }
    else
    {
        RECT rc = { 0,0,static_cast<LONG>(desc.width),static_cast<LONG>(desc.height) };
        AdjustWindowRect(&rc, style, FALSE);
        w = rc.right - rc.left;
        h = rc.bottom - rc.top;
        if (haveMonitor)
        {
            const int workW = mi.rcWork.right - mi.rcWork.left;
            const int workH = mi.rcWork.bottom - mi.rcWork.top;

            // 画面に収まらない大きさは作業領域に合わせる
            if (w > workW) w = workW;
            if (h > workH) h = workH;
            if (desc.centered)
            {
                x = mi.rcWork.left + (workW - w) / 2;
                y = mi.rcWork.top + (workH - h) / 2;
            }
        }
    }

    m_hwnd = CreateWindowExW(
        0, L"FaluEngineWnd", desc.title.c_str(),
        style,
        x,y,w,h,
        nullptr, nullptr, hInstance, this
    );

    if (!m_hwnd) {
        LOG_ERROR("CreateWindowExW failed");
        return false;
    }

    ShowWindow(m_hwnd, SW_SHOW);
    UpdateWindow(m_hwnd);

    // 実際のクライアント領域サイズ
    RECT client = {};
    if (GetClientRect(m_hwnd, &client))
    {
        m_width = static_cast<uint32_t>(client.right - client.left);
        m_height = static_cast<uint32_t>(client.bottom - client.top);
    }

    LOG_INFO("Win32Window created ({}x{}{})", m_width, m_height,desc.borderless ? ", borderless" : "");
    return true;
}

void Win32Window::destroy() {
    if (m_hwnd) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
}

bool Win32Window::pollEvents() {
    MSG msg = {};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) return false;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return true;
}

LRESULT CALLBACK Win32Window::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Win32Window* self = nullptr;

    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCT*>(lp);
        self = static_cast<Win32Window*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<Win32Window*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }
    if (FaluEngine::ImGuiLayer::handleWin32Message(hwnd, msg, wp, lp))
        return true;

    switch (msg) {
            
    case WM_SIZE:
        if (self && wp != SIZE_MINIMIZED) {
            self->m_width  = LOWORD(lp);
            self->m_height = HIWORD(lp);
            if (self->m_onResize) self->m_onResize(self->m_width, self->m_height);
        }
        return 0;
    case WM_DPICHANGED:
    {
        const RECT* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top,
            r->right - r->left, r->bottom - r->top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DROPFILES:
    {
        HDROP drop = reinterpret_cast<HDROP>(wp);
        FilesDroppedEvent ev;
        const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; ++i)
        {
            const UINT len = DragQueryFileW(drop, i, nullptr, 0);
            std::wstring buf(static_cast<size_t>(len) + 1, L'\0');
            DragQueryFileW(drop, i, buf.data(), len + 1);
            buf.resize(len);
            ev.paths.emplace_back(buf);
        }
        POINT pt = {};
        DragQueryPoint(drop, &pt);
        ClientToScreen(hwnd, &pt);
        ev.screenX = static_cast<float>(pt.x);
        ev.screenY = static_cast<float>(pt.y);
        DragFinish(drop);
        EventBus::get().publish(ev);
        return 0;
    }
    case WM_KEYDOWN:
        InputManager::get().onKeyDown(
            static_cast<uint16_t>(wp), (lp & 0x40000000) != 0);
        return 0;
    case WM_KEYUP:
        InputManager::get().onKeyup(static_cast<uint16_t>(wp));
        return 0;
    case WM_MOUSEMOVE:
        InputManager::get().onMouseMove(
            static_cast<float>(GET_X_LPARAM(lp)),
            static_cast<float>(GET_Y_LPARAM(lp))
        );
        return 0;
    case WM_LBUTTONDOWN:
        InputManager::get().onMouseButtonDown(MouseButton::Left); return 0;
    case WM_LBUTTONUP:
        InputManager::get().onMouseButtonUp(MouseButton::Left); return 0;
    case WM_RBUTTONDOWN:
        InputManager::get().onMouseButtonDown(MouseButton::Right); return 0;
    case WM_RBUTTONUP:
        InputManager::get().onMouseButtonUp(MouseButton::Right); return 0;
    case WM_MBUTTONDOWN:
        InputManager::get().onMouseButtonDown(MouseButton::Middle); return 0;
    case WM_MBUTTONUP:
        InputManager::get().onMouseButtonUp(MouseButton::Middle); return 0;

    case WM_MOUSEWHEEL:
        InputManager::get().onMouseScroll(
            static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA);
        return 0;
    case WM_CLOSE:
        if (self && self->m_onCloseRequest && !self->m_onCloseRequest())
            return 0;
        break;
    case WM_DESTROY:
        if (self && self->m_onClose) self->m_onClose();
        PostQuitMessage(0);
        return 0;
    case WM_ACTIVATEAPP:
        EventBus::get().publish(WindowFocusEvent{ wp != FALSE });
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace FaluEngine
