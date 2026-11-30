#include "common.h"
#include "backup.h"
#include "engine.h"
#include "i18n.h"
#include "settings.h"
#include "ui.h"
#include "util.h"
#include <objbase.h>

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    // Keep the process-wide MTA alive so COM objects created on worker threads stay valid.
    CO_MTA_USAGE_COOKIE mtaCookie = nullptr;
    CoIncrementMTAUsage(&mtaCookie);

    Settings settings;
    settings.Load();
    i18n::SetLanguage(settings.lang);

    // Headless mode used by the scheduled task: scan + install everything (backup + restore point included).
    if (wcsstr(GetCommandLineW(), L"--auto") != nullptr) {
        Engine engine(settings);
        return engine.RunAuto();
    }

    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\Tavrynexo.DriverUpdater.Single");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"TavrynexoDriverUpdaterWnd", nullptr);
        if (other) {
            ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        return 0;
    }

    // We are the only running instance: undo a restore-point registry change left behind by an interrupted run.
    RecoverRestorePointRegistry();

    int rc = 0;
    {
        Engine engine(settings);
        MainWindow window(inst, engine, settings);
        if (!window.Create(show)) {
            MessageBoxW(nullptr, L"Failed to initialize the user interface (Direct2D).", L"Tavrynexo Driver Updater", MB_ICONERROR);
            rc = 1;
        } else {
            MSG msg;
            while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            rc = (int)msg.wParam;
        }
    }
    if (mutex) CloseHandle(mutex);
    return rc;
}
