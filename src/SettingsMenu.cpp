#include "pch.h"
#include "SettingsMenu.h"
#include "Settings.h"
#include "../resources/resource.h"

namespace BatteryTray
{

SettingsMenu::SettingsMenu(HWND hwnd)
    : m_hwnd(hwnd)
{
}

void SettingsMenu::Show(HWND hwnd)
{
    auto& settings = Settings::Instance();
    const int currentThreshold = settings.GetThreshold();
    const int currentInterval  = settings.GetIntervalMinutes();
    const bool currentAutoStart = settings.GetAutoStart();

    // --- Threshold submenu ---
    HMENU hThresholdMenu = CreatePopupMenu();
    AppendMenuW(hThresholdMenu, MF_STRING, IDM_THRESHOLD_10, L"10%");
    AppendMenuW(hThresholdMenu, MF_STRING, IDM_THRESHOLD_15, L"15%");
    AppendMenuW(hThresholdMenu, MF_STRING, IDM_THRESHOLD_20, L"20%");
    AppendMenuW(hThresholdMenu, MF_STRING, IDM_THRESHOLD_25, L"25%");
    AppendMenuW(hThresholdMenu, MF_STRING, IDM_THRESHOLD_30, L"30%");

    // Check current threshold
    struct { int value; UINT id; } thresholds[] = {
        { 10, IDM_THRESHOLD_10 }, { 15, IDM_THRESHOLD_15 },
        { 20, IDM_THRESHOLD_20 }, { 25, IDM_THRESHOLD_25 },
        { 30, IDM_THRESHOLD_30 }
    };
    for (const auto& t : thresholds)
    {
        if (t.value == currentThreshold)
            CheckMenuItem(hThresholdMenu, t.id, MF_BYCOMMAND | MF_CHECKED);
    }

    // --- Interval submenu ---
    HMENU hIntervalMenu = CreatePopupMenu();
    AppendMenuW(hIntervalMenu, MF_STRING, IDM_INTERVAL_1,  L"1 \x5206\x9418");   // 1 分鐘
    AppendMenuW(hIntervalMenu, MF_STRING, IDM_INTERVAL_5,  L"5 \x5206\x9418");   // 5 分鐘
    AppendMenuW(hIntervalMenu, MF_STRING, IDM_INTERVAL_10, L"10 \x5206\x9418");  // 10 分鐘

    // Check current interval
    struct { int value; UINT id; } intervals[] = {
        { 1, IDM_INTERVAL_1 }, { 5, IDM_INTERVAL_5 }, { 10, IDM_INTERVAL_10 }
    };
    for (const auto& i : intervals)
    {
        if (i.value == currentInterval)
            CheckMenuItem(hIntervalMenu, i.id, MF_BYCOMMAND | MF_CHECKED);
    }

    // --- Main popup menu ---
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hThresholdMenu),
                L"\x901A\x77E5\x95BE\x503C");          // 通知閾值
    AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hIntervalMenu),
                L"\x66F4\x65B0\x9593\x9694");            // 更新間隔
    AppendMenuW(hMenu, MF_STRING | (currentAutoStart ? MF_CHECKED : MF_UNCHECKED),
                IDM_AUTOSTART,
                L"\x958B\x6A5F\x81EA\x52D5\x555F\x52D5"); // 開機自動啟動
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, IDM_EXIT,
                L"\x7D50\x675F\x7A0B\x5F0F");            // 結束程式

    // Standard tray-icon menu pattern
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);

    DestroyMenu(hMenu);
}

void SettingsMenu::HandleCommand(WORD commandId)
{
    auto& settings = Settings::Instance();

    switch (commandId)
    {
    // --- Threshold ---
    case IDM_THRESHOLD_10:
        settings.SetThreshold(10);
        settings.Save();
        break;
    case IDM_THRESHOLD_15:
        settings.SetThreshold(15);
        settings.Save();
        break;
    case IDM_THRESHOLD_20:
        settings.SetThreshold(20);
        settings.Save();
        break;
    case IDM_THRESHOLD_25:
        settings.SetThreshold(25);
        settings.Save();
        break;
    case IDM_THRESHOLD_30:
        settings.SetThreshold(30);
        settings.Save();
        break;

    // --- Interval ---
    case IDM_INTERVAL_1:
        settings.SetIntervalMinutes(1);
        settings.Save();
        break;
    case IDM_INTERVAL_5:
        settings.SetIntervalMinutes(5);
        settings.Save();
        break;
    case IDM_INTERVAL_10:
        settings.SetIntervalMinutes(10);
        settings.Save();
        break;

    // --- Auto-start toggle ---
    case IDM_AUTOSTART:
        settings.SetAutoStart(!settings.GetAutoStart());
        settings.Save();
        break;

    // --- Exit ---
    case IDM_EXIT:
        PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
        break;

    default:
        break;
    }
}

} // namespace BatteryTray
