#include "pch.h"
#include "DeviceFlyout.h"
#include "../resources/resource.h"

#include <dwmapi.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <cstdio>

#pragma comment(lib, "uxtheme.lib")

using namespace BatteryTray;

static constexpr wchar_t kFlyoutClass[] = L"BatteryTrayFlyout";
static DeviceFlyout* g_flyoutInstance = nullptr;

// ── Constructor / Destructor ────────────────────────────────────
DeviceFlyout::DeviceFlyout(HWND ownerHwnd)
    : m_ownerHwnd(ownerHwnd) {
    g_flyoutInstance = this;
    DetectTheme();
    CreateFlyoutWindow();
}

DeviceFlyout::~DeviceFlyout() {
    if (m_flyoutHwnd) {
        DestroyWindow(m_flyoutHwnd);
        m_flyoutHwnd = nullptr;
    }
    g_flyoutInstance = nullptr;
}

// ── Theme detection ─────────────────────────────────────────────
void DeviceFlyout::DetectTheme() {
    try {
        using namespace winrt::Windows::UI::ViewManagement;
        UISettings settings;
        auto fg = settings.GetColorValue(UIColorType::Foreground);
        // If foreground is light, we're in dark mode
        m_isDarkTheme = (fg.R > 128);
    } catch (...) {
        m_isDarkTheme = false;
    }

    if (m_isDarkTheme) {
        m_bgColor      = RGB(32, 32, 32);
        m_textColor    = RGB(255, 255, 255);
        m_subtextColor = RGB(160, 160, 160);
        m_hoverColor   = RGB(50, 50, 50);
        m_borderColor  = RGB(60, 60, 60);
    } else {
        m_bgColor      = RGB(243, 243, 243);
        m_textColor    = RGB(0, 0, 0);
        m_subtextColor = RGB(100, 100, 100);
        m_hoverColor   = RGB(230, 230, 230);
        m_borderColor  = RGB(200, 200, 200);
    }
}

// ── Create flyout window ────────────────────────────────────────
void DeviceFlyout::CreateFlyoutWindow() {
    static bool classRegistered = false;
    if (!classRegistered) {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = FlyoutWndProc;
        wc.hInstance      = GetModuleHandleW(nullptr);
        wc.lpszClassName  = kFlyoutClass;
        wc.hCursor        = LoadCursorW(nullptr, IDC_ARROW);
        wc.style          = CS_HREDRAW | CS_VREDRAW;
        RegisterClassExW(&wc);
        classRegistered = true;
    }

    m_flyoutHwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kFlyoutClass, L"",
        WS_POPUP,
        0, 0, kFlyoutWidth, 100,
        m_ownerHwnd, nullptr, GetModuleHandleW(nullptr), nullptr);

    // Enable rounded corners (Windows 11)
    enum DWMWINDOWATTRIBUTE_EXTRA {
        DWMWA_WINDOW_CORNER_PREFERENCE_EX = 33
    };
    enum DWM_WINDOW_CORNER_PREFERENCE_EX {
        DWMWCP_ROUND_EX = 2
    };
    INT cornerPref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(m_flyoutHwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/,
                          &cornerPref, sizeof(cornerPref));

    // Enable Mica/Acrylic backdrop (Windows 11 Build 22000+)
    // DWMWA_SYSTEMBACKDROP_TYPE = 38
    INT backdropType = 3; // DWMSBT_TRANSIENTWINDOW (Acrylic)
    DwmSetWindowAttribute(m_flyoutHwnd, 38 /*DWMWA_SYSTEMBACKDROP_TYPE*/,
                          &backdropType, sizeof(backdropType));
}

// ── WndProc ─────────────────────────────────────────────────────
LRESULT CALLBACK DeviceFlyout::FlyoutWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* self = g_flyoutInstance;
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        self->Paint(hdc, rc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        int y = GET_Y_LPARAM(lp);
        int newIndex = -1;
        if (y >= self->kHeaderHeight && !self->m_devices.empty()) {
            newIndex = (y - self->kHeaderHeight) / self->kItemHeight;
            if (newIndex >= static_cast<int>(self->m_devices.size()))
                newIndex = -1;
        }
        if (newIndex != self->m_hoveredIndex) {
            self->m_hoveredIndex = newIndex;
            InvalidateRect(hwnd, nullptr, FALSE);
        }

        // Track mouse leave
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }

    case WM_MOUSELEAVE:
        if (self->m_hoveredIndex != -1) {
            self->m_hoveredIndex = -1;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) {
            self->Hide();
        }
        return 0;

    case WM_ERASEBKGND:
        return 1; // We handle painting ourselves
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ── Toggle / Show / Hide ────────────────────────────────────────
void DeviceFlyout::Toggle(const std::vector<BluetoothDevice>& devices) {
    if (m_visible)
        Hide();
    else
        Show(devices);
}

bool DeviceFlyout::IsVisible() const {
    return m_visible;
}

void DeviceFlyout::Show(const std::vector<BluetoothDevice>& devices) {
    DetectTheme(); // Re-detect in case theme changed
    m_devices = devices;
    m_hoveredIndex = -1;

    // Calculate height
    int itemCount = static_cast<int>(m_devices.size());
    int contentHeight;
    if (itemCount == 0) {
        contentHeight = kHeaderHeight + kItemHeight + kFooterHeight; // Empty state
    } else {
        contentHeight = kHeaderHeight + (itemCount * kItemHeight) + kFooterHeight;
    }

    PositionNearTray();

    RECT workArea;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);

    // Get tray icon position to anchor the flyout
    POINT cursorPos;
    GetCursorPos(&cursorPos);

    int x = cursorPos.x - kFlyoutWidth / 2;
    int y = workArea.bottom - contentHeight - 12; // 12px gap from taskbar

    // Clamp to work area
    if (x < workArea.left) x = workArea.left + 4;
    if (x + kFlyoutWidth > workArea.right) x = workArea.right - kFlyoutWidth - 4;

    SetWindowPos(m_flyoutHwnd, HWND_TOPMOST, x, y, kFlyoutWidth, contentHeight,
                 SWP_NOACTIVATE);
    ShowWindow(m_flyoutHwnd, SW_SHOWNOACTIVATE);
    SetForegroundWindow(m_flyoutHwnd);
    m_visible = true;
    InvalidateRect(m_flyoutHwnd, nullptr, TRUE);
}

void DeviceFlyout::Hide() {
    ShowWindow(m_flyoutHwnd, SW_HIDE);
    m_visible = false;
}

void DeviceFlyout::UpdateDevices(const std::vector<BluetoothDevice>& devices) {
    m_devices = devices;
    if (m_visible)
        InvalidateRect(m_flyoutHwnd, nullptr, TRUE);
}

// ── Painting ────────────────────────────────────────────────────
void DeviceFlyout::Paint(HDC hdc, const RECT& rc) {
    // Double-buffer
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

    // Background
    HBRUSH bgBrush = CreateSolidBrush(m_bgColor);
    FillRect(memDC, &rc, bgBrush);
    DeleteObject(bgBrush);

    SetBkMode(memDC, TRANSPARENT);

    if (m_devices.empty()) {
        // Empty state
        HFONT hFont = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH, L"Segoe UI");
        HFONT oldFont = (HFONT)SelectObject(memDC, hFont);
        SetTextColor(memDC, m_subtextColor);

        RECT textRc = { kPadding, kHeaderHeight, rc.right - kPadding,
                         kHeaderHeight + kItemHeight };
        DrawTextW(memDC, L"尚未偵測到藍牙設備", -1, &textRc,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SelectObject(memDC, oldFont);
        DeleteObject(hFont);
    } else {
        // Device list
        int y = kHeaderHeight;
        for (int i = 0; i < static_cast<int>(m_devices.size()); ++i) {
            PaintDevice(memDC, m_devices[i], y, rc.right, i == m_hoveredIndex);
            y += kItemHeight;
        }

        // Footer: last updated time
        if (!m_devices.empty()) {
            auto now = std::chrono::system_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::minutes>(
                now - m_devices[0].lastUpdated).count();

            wchar_t footer[128];
            if (elapsed < 1)
                wcscpy_s(footer, L"\u525B\u525B\u66F4\u65B0");        // 剛剛更新
            else
                swprintf_s(footer, 128,
                           L"\u4E0A\u6B21\u66F4\u65B0: %lld \u5206\u9418\u524D",  // 上次更新: X 分鐘前
                           static_cast<long long>(elapsed));

            HFONT hFont = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                       DEFAULT_PITCH, L"Segoe UI");
            HFONT oldFont = (HFONT)SelectObject(memDC, hFont);
            SetTextColor(memDC, m_subtextColor);

            RECT footerRc = { kPadding, y + 4, rc.right - kPadding, y + kFooterHeight };
            DrawTextW(memDC, footer, -1, &footerRc, DT_CENTER | DT_SINGLELINE);

            SelectObject(memDC, oldFont);
            DeleteObject(hFont);
        }
    }

    // Copy to screen
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

void DeviceFlyout::PaintDevice(HDC hdc, const BluetoothDevice& device,
                                int y, int width, bool isHovered) {
    // Hover highlight
    if (isHovered) {
        RECT hoverRc = { 4, y, width - 4, y + kItemHeight };
        HBRUSH hoverBrush = CreateSolidBrush(m_hoverColor);
        // Round rect for hover
        HPEN oldPen = (HPEN)SelectObject(hdc, GetStockObject(NULL_PEN));
        HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, hoverBrush);
        RoundRect(hdc, hoverRc.left, hoverRc.top, hoverRc.right, hoverRc.bottom, 6, 6);
        SelectObject(hdc, oldBrush);
        SelectObject(hdc, oldPen);
        DeleteObject(hoverBrush);
    }

    int xOffset = kPadding + 4;

    // Bluetooth icon (simple circle indicator)
    HBRUSH dotBrush;
    if (device.isConnected) {
        dotBrush = CreateSolidBrush(RGB(0, 120, 215)); // Blue for connected
    } else {
        dotBrush = CreateSolidBrush(m_subtextColor);
    }
    RECT dotRc = { xOffset, y + kItemHeight / 2 - 5, xOffset + 10, y + kItemHeight / 2 + 5 };
    HRGN dotRgn = CreateEllipticRgnIndirect(&dotRc);
    FillRgn(hdc, dotRgn, dotBrush);
    DeleteObject(dotRgn);
    DeleteObject(dotBrush);
    xOffset += 18;

    // Device name
    HFONT nameFont = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH, L"Segoe UI");
    HFONT oldFont = (HFONT)SelectObject(hdc, nameFont);
    SetTextColor(hdc, m_textColor);

    RECT nameRc = { xOffset, y + 6, width - kPadding - kBatteryBarWidth - 40, y + 26 };
    DrawTextW(hdc, device.name.c_str(), -1, &nameRc,
              DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(hdc, oldFont);
    DeleteObject(nameFont);

    // Battery percentage text
    wchar_t levelText[16];
    if (device.batteryLevel <= 100)
        swprintf_s(levelText, L"%d%%", device.batteryLevel);
    else
        wcscpy_s(levelText, L"N/A");

    HFONT levelFont = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH, L"Segoe UI");
    oldFont = (HFONT)SelectObject(hdc, levelFont);
    SetTextColor(hdc, m_subtextColor);

    RECT levelRc = { width - kPadding - kBatteryBarWidth - 36, y + 6,
                     width - kPadding - kBatteryBarWidth - 4, y + 24 };
    DrawTextW(hdc, levelText, -1, &levelRc, DT_RIGHT | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
    DeleteObject(levelFont);

    // Battery bar
    int barX = width - kPadding - kBatteryBarWidth;
    int barY = y + (kItemHeight - kBatteryBarHeight) / 2;
    DrawBatteryBar(hdc, barX, barY, kBatteryBarWidth, kBatteryBarHeight, device.batteryLevel);

    // Device type label
    HFONT typeFont = CreateFontW(-10, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH, L"Segoe UI");
    oldFont = (HFONT)SelectObject(hdc, typeFont);
    SetTextColor(hdc, m_subtextColor);

    const wchar_t* typeStr = (device.type == DeviceType::BLE) ? L"BLE" : L"Classic";
    RECT typeRc = { xOffset, y + 26, width - kPadding - kBatteryBarWidth - 40, y + kItemHeight - 4 };
    DrawTextW(hdc, typeStr, -1, &typeRc, DT_LEFT | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
    DeleteObject(typeFont);
}

void DeviceFlyout::DrawBatteryBar(HDC hdc, int x, int y, int width, int height, uint8_t level) {
    // Battery outline
    HPEN outlinePen = CreatePen(PS_SOLID, 1, m_subtextColor);
    HPEN oldPen = (HPEN)SelectObject(hdc, outlinePen);
    HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));

    // Main body (leave space for terminal nub)
    int bodyWidth = width - 4;
    RoundRect(hdc, x, y, x + bodyWidth, y + height, 3, 3);

    // Terminal nub
    HBRUSH nubBrush = CreateSolidBrush(m_subtextColor);
    RECT nubRc = { x + bodyWidth, y + height / 2 - 2, x + width, y + height / 2 + 2 };
    FillRect(hdc, &nubRc, nubBrush);
    DeleteObject(nubBrush);

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(outlinePen);

    // Fill
    if (level <= 100) {
        COLORREF fillColor;
        if (level > 50)       fillColor = RGB(16, 185, 129);  // Green
        else if (level >= 20) fillColor = RGB(245, 158, 11);  // Yellow/amber
        else                  fillColor = RGB(239, 68, 68);    // Red

        int fillWidth = static_cast<int>((bodyWidth - 4) * level / 100.0);
        if (fillWidth < 1 && level > 0) fillWidth = 1;

        HBRUSH fillBrush = CreateSolidBrush(fillColor);
        RECT fillRc = { x + 2, y + 2, x + 2 + fillWidth, y + height - 2 };
        FillRect(hdc, &fillRc, fillBrush);
        DeleteObject(fillBrush);
    }
}

// ── Positioning ─────────────────────────────────────────────────
void DeviceFlyout::PositionNearTray() {
    // This is handled in Show() where we position relative to cursor/taskbar
}
