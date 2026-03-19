#pragma once

#include "Models/BluetoothDevice.h"
#include <vector>

namespace BatteryTray {

class DeviceFlyout {
public:
    explicit DeviceFlyout(HWND ownerHwnd);
    ~DeviceFlyout();

    void Toggle(const std::vector<BluetoothDevice>& devices);
    void UpdateDevices(const std::vector<BluetoothDevice>& devices);
    bool IsVisible() const;

private:
    static LRESULT CALLBACK FlyoutWndProc(HWND, UINT, WPARAM, LPARAM);
    void CreateFlyoutWindow();
    void PositionNearTray();
    void Show(const std::vector<BluetoothDevice>& devices);
    void Hide();
    void Paint(HDC hdc, const RECT& rc);
    void PaintDevice(HDC hdc, const BluetoothDevice& device, int y, int width, bool isHovered);
    void DrawBatteryBar(HDC hdc, int x, int y, int width, int height, uint8_t level);

    HWND m_ownerHwnd = nullptr;
    HWND m_flyoutHwnd = nullptr;
    bool m_visible = false;
    int  m_hoveredIndex = -1;
    std::vector<BluetoothDevice> m_devices;

    // Layout constants
    static constexpr int kItemHeight = 48;
    static constexpr int kPadding = 12;
    static constexpr int kFlyoutWidth = 320;
    static constexpr int kHeaderHeight = 8;
    static constexpr int kFooterHeight = 32;
    static constexpr int kBatteryBarWidth = 60;
    static constexpr int kBatteryBarHeight = 10;
    static constexpr int kCornerRadius = 8;

    // Theme
    bool m_isDarkTheme = false;
    void DetectTheme();
    COLORREF m_bgColor{};
    COLORREF m_textColor{};
    COLORREF m_subtextColor{};
    COLORREF m_hoverColor{};
    COLORREF m_borderColor{};
};

} // namespace BatteryTray
