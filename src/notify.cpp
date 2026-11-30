#include "notify.h"
#include "util.h"
#include "../resources/resource.h"
#include <shellapi.h>

namespace {
const UINT kTrayMsg = WM_APP + 10;
const wchar_t* kClass = L"TavrynexoNotifyWnd";

LRESULT CALLBACK NotifyProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case kTrayMsg:
            if (LOWORD(l) == NIN_BALLOONUSERCLICK) {
                ShellExecuteW(nullptr, L"open", util::ExePath().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                PostQuitMessage(0);
            } else if (LOWORD(l) == NIN_BALLOONTIMEOUT) {
                PostQuitMessage(0);
            }
            return 0;
        case WM_TIMER:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
}  // namespace

void ShowNotification(const std::wstring& title, const std::wstring& text) {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = NotifyProc;
    wc.hInstance = inst;
    wc.lpszClassName = kClass;
    RegisterClassW(&wc);
    HWND h = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!h) return;

    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = h;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE | NIF_INFO;
    nid.uCallbackMessage = kTrayMsg;
    nid.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APPICON));
    wcsncpy_s(nid.szTip, L"Tavrynexo Driver Updater", _TRUNCATE);
    wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(nid.szInfo, text.c_str(), _TRUNCATE);
    nid.dwInfoFlags = NIIF_INFO;
    if (Shell_NotifyIconW(NIM_ADD, &nid)) {
        SetTimer(h, 1, 12000, nullptr);   // give the user time to click
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Shell_NotifyIconW(NIM_DELETE, &nid);
    }
    DestroyWindow(h);
}
