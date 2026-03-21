#include "pch.h"
#include "Settings.h"
#include "TrayIcon.h"
#include "DynamicIcon.h"
#include "BluetoothMonitor.h"
#include "DeviceFlyout.h"
#include "SettingsMenu.h"
#include "NotificationManager.h"
#include "../resources/resource.h"

#include <gdiplus.h>

using namespace BatteryTray;

// ── Forward declarations ────────────────────────────────────────
static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
static void OnTimer(HWND hwnd);

// ── Globals ─────────────────────────────────────────────────────
static constexpr wchar_t kWindowClass[] = L"BatteryTrayHiddenWnd";
static constexpr UINT_PTR kTimerId = 1;

static std::unique_ptr<TrayIcon>             g_trayIcon;
static std::unique_ptr<BluetoothMonitor>     g_btMonitor;
static std::unique_ptr<DeviceFlyout>         g_flyout;
static std::unique_ptr<SettingsMenu>         g_settingsMenu;
static std::unique_ptr<NotificationManager>  g_notifier;
static ULONG_PTR                             g_gdiplusToken = 0;

// ── Helpers ─────────────────────────────────────────────────────
static void UpdateAll(HWND hwnd) {
    auto devices = g_btMonitor->GetDevices();

    // Find the lowest battery level among connected devices for the tray icon
    uint8_t minLevel = 255;
    int connectedCount = 0;
    for (auto& d : devices) {
        if (d.isConnected) {
            ++connectedCount;
            if (d.batteryLevel <= 100 && d.batteryLevel < minLevel)
                minLevel = d.batteryLevel;
        }
    }

    // Update tray icon
    HICON icon = DynamicIcon::Create(connectedCount > 0 ? minLevel : uint8_t(255));
    std::wstring tooltip = L"BatteryTray";
    if (connectedCount > 0) {
        tooltip += L" — ";
        tooltip += std::to_wstring(connectedCount);
        tooltip += L" device(s)";
        if (minLevel <= 100) {
            tooltip += L", min ";
            tooltip += std::to_wstring(minLevel);
            tooltip += L"%";
        }
    }
    g_trayIcon->Update(icon, tooltip);
    DestroyIcon(icon);

    // Check notifications
    g_notifier->CheckAndNotify(devices, Settings::Instance().GetThreshold());

    // Update flyout if visible
    if (g_flyout)
        g_flyout->UpdateDevices(devices);
}

// ── WndProc ─────────────────────────────────────────────────────
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_TRAYICON:
        switch (LOWORD(lp)) {
        case WM_LBUTTONUP:
            if (!g_flyout)
                g_flyout = std::make_unique<DeviceFlyout>(hwnd);
            g_flyout->Toggle(g_btMonitor->GetDevices());
            break;
        case WM_RBUTTONUP:
            g_settingsMenu->Show(hwnd);
            break;
        }
        return 0;

    case WM_TIMER:
        if (wp == kTimerId) OnTimer(hwnd);
        return 0;

    case WM_SCAN_COMPLETE:
        UpdateAll(hwnd);
        return 0;

    case WM_COMMAND:
        g_settingsMenu->HandleCommand(LOWORD(wp));
        // Interval may have changed — reset timer
        SetTimer(hwnd, kTimerId,
                 Settings::Instance().GetIntervalMinutes() * 60 * 1000, nullptr);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, kTimerId);
        g_btMonitor->StopWatcher();
        g_trayIcon.reset();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ── Timer callback ──────────────────────────────────────────────
static void OnTimer(HWND hwnd) {
    g_btMonitor->StartScan(hwnd);
}

// ── Entry point ─────────────────────────────────────────────────
int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    // ── --dump-props diagnostic mode ────────────────────────────────
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        bool dumpProps = false;
        if (argv) {
            for (int i = 1; i < argc; ++i)
                if (wcscmp(argv[i], L"--dump-props") == 0) { dumpProps = true; break; }
            LocalFree(argv);
        }

        if (dumpProps) {
            AllocConsole();
            FILE* fp = nullptr;
            freopen_s(&fp, "CONOUT$", "w", stdout);
            FILE* fp_in = nullptr;
            freopen_s(&fp_in, "CONIN$", "r", stdin);

            winrt::init_apartment(winrt::apartment_type::multi_threaded);

            printf("=== BatteryTray --dump-props ===\n");
            BatteryTray::BluetoothMonitor monitor;
            monitor.DumpClassicProps();
            printf("Press Enter to exit...\n");
            getchar();

            winrt::uninit_apartment();
            return 0;
        }
    }
    // ── end --dump-props ─────────────────────────────────────────────

    // Prevent multiple instances
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"BatteryTray_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(hMutex);
        return 0;
    }

    // COM + WinRT initialization
    winrt::init_apartment(winrt::apartment_type::single_threaded);

    // GDI+ initialization
    Gdiplus::GdiplusStartupInput gdipInput;
    Gdiplus::GdiplusStartup(&g_gdiplusToken, &gdipInput, nullptr);

    // Load settings
    Settings::Instance().Load();

    // Register hidden window class
    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance      = hInstance;
    wc.lpszClassName  = kWindowClass;
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(0, kWindowClass, L"BatteryTray",
                                0, 0, 0, 0, 0,
                                HWND_MESSAGE, nullptr, hInstance, nullptr);
    if (!hwnd) return 1;

    // Initialize modules
    g_trayIcon     = std::make_unique<TrayIcon>(hwnd);
    g_btMonitor    = std::make_unique<BluetoothMonitor>();
    g_settingsMenu = std::make_unique<SettingsMenu>(hwnd);
    g_notifier     = std::make_unique<NotificationManager>();

    // Trigger first scan after message loop starts (avoids blocking the STA
    // before the message pump is running, which WinRT async operations need)
    PostMessageW(hwnd, WM_TIMER, kTimerId, 0);

    // Start DeviceWatcher — triggers immediate scan on connect/disconnect.
    g_btMonitor->StartWatcher(hwnd);

    // Start periodic timer
    SetTimer(hwnd, kTimerId,
             Settings::Instance().GetIntervalMinutes() * 60 * 1000, nullptr);

    // Message loop
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    // Cleanup
    g_flyout.reset();
    g_settingsMenu.reset();
    g_notifier.reset();
    g_btMonitor.reset();
    g_trayIcon.reset();

    Gdiplus::GdiplusShutdown(g_gdiplusToken);
    winrt::uninit_apartment();
    CloseHandle(hMutex);
    return static_cast<int>(msg.wParam);
}
