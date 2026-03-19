#include "pch.h"
#include "TrayIcon.h"

namespace BatteryTray {

TrayIcon::TrayIcon(HWND hwnd)
{
    ZeroMemory(&m_nid, sizeof(m_nid));
    m_nid.cbSize   = sizeof(NOTIFYICONDATAW);
    m_nid.hWnd     = hwnd;
    m_nid.uID      = 1;
    m_nid.uFlags   = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    m_nid.uCallbackMessage = WM_TRAYICON;
    m_nid.hIcon    = LoadIconW(nullptr, IDI_APPLICATION); // default until first Update()
    wcscpy_s(m_nid.szTip, L"BatteryTray");

    Shell_NotifyIconW(NIM_ADD, &m_nid);

    m_nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &m_nid);
}

TrayIcon::~TrayIcon()
{
    Shell_NotifyIconW(NIM_DELETE, &m_nid);
}

void TrayIcon::Update(HICON icon, const std::wstring& tooltip)
{
    m_nid.uFlags = NIF_ICON | NIF_TIP;
    m_nid.hIcon  = icon;

    // szTip is 128 wchar_t → max 127 chars + null terminator
    wcsncpy_s(m_nid.szTip, tooltip.c_str(), _TRUNCATE);

    Shell_NotifyIconW(NIM_MODIFY, &m_nid);
}

} // namespace BatteryTray
