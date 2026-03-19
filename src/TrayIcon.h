#pragma once

#include "../resources/resource.h"
#include <windows.h>
#include <shellapi.h>
#include <string>

namespace BatteryTray {

class TrayIcon {
public:
    explicit TrayIcon(HWND hwnd);
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    void Update(HICON icon, const std::wstring& tooltip);

private:
    NOTIFYICONDATAW m_nid{};
};

} // namespace BatteryTray
