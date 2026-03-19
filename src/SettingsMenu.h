#pragma once

#include <Windows.h>

namespace BatteryTray
{

class SettingsMenu
{
public:
    explicit SettingsMenu(HWND hwnd);

    void Show(HWND hwnd);
    void HandleCommand(WORD commandId);

private:
    HWND m_hwnd;
};

} // namespace BatteryTray
