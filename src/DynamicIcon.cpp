#include "pch.h"
#include "DynamicIcon.h"

using namespace Gdiplus;

namespace BatteryTray {

HICON DynamicIcon::Create(uint8_t batteryLevel)
{
    // Use system small icon size for proper tray display
    const int size = GetSystemMetrics(SM_CXSMICON);

    // ── Create 32bpp DIB for drawing ────────────────────────────
    BITMAPV5HEADER bmi = {};
    bmi.bV5Size        = sizeof(bmi);
    bmi.bV5Width       = size;
    bmi.bV5Height      = -size; // top-down
    bmi.bV5Planes      = 1;
    bmi.bV5BitCount    = 32;
    bmi.bV5Compression = BI_BITFIELDS;
    bmi.bV5RedMask     = 0x00FF0000;
    bmi.bV5GreenMask   = 0x0000FF00;
    bmi.bV5BlueMask    = 0x000000FF;
    bmi.bV5AlphaMask   = 0xFF000000;

    void* pBits = nullptr;
    HDC hdc = GetDC(nullptr);
    HBITMAP hBmp = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bmi),
                                    DIB_RGB_COLORS, &pBits, nullptr, 0);
    ReleaseDC(nullptr, hdc);

    if (!hBmp || !pBits)
        return LoadIconW(nullptr, IDI_APPLICATION);

    // Zero out (fully transparent black)
    ZeroMemory(pBits, size * size * 4);

    // ── Draw with GDI+ onto the DIB ─────────────────────────────
    {
        HDC memDC = CreateCompatibleDC(nullptr);
        HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, hBmp);

        Bitmap bmpWrapper(size, size, size * 4, PixelFormat32bppARGB,
                          reinterpret_cast<BYTE*>(pBits));
        Graphics gfx(&bmpWrapper);
        gfx.SetSmoothingMode(SmoothingModeNone);

        // Scale layout to icon size
        float scale = size / 16.0f;
        int bLeft   = (int)(1 * scale);
        int bTop    = (int)(3 * scale);
        int bW      = (int)(11 * scale);
        int bH      = (int)(10 * scale);
        int nubLeft = bLeft + bW;
        int nubTop  = (int)(6 * scale);
        int nubW    = (int)(2 * scale) + 1;
        int nubH    = (int)(4 * scale);
        int fLeft   = bLeft + 1;
        int fTop    = bTop + 1;
        int fMaxW   = bW - 2;
        int fH      = bH - 2;

        // Outline
        Pen outlinePen(Color(255, 200, 200, 200), 1.0f);
        gfx.DrawRectangle(&outlinePen, bLeft, bTop, bW - 1, bH - 1);

        // Nub
        SolidBrush nubBrush(Color(255, 200, 200, 200));
        gfx.FillRectangle(&nubBrush, nubLeft, nubTop, nubW, nubH);

        // Fill
        if (batteryLevel != 255 && batteryLevel <= 100)
        {
            Color fillColor;
            if (batteryLevel > 50)       fillColor = Color(255, 76, 175, 80);
            else if (batteryLevel >= 20) fillColor = Color(255, 255, 193, 7);
            else                         fillColor = Color(255, 244, 67, 54);

            int fillW = (int)(batteryLevel / 100.0f * fMaxW + 0.5f);
            if (fillW < 1 && batteryLevel > 0) fillW = 1;

            SolidBrush fillBrush(fillColor);
            gfx.FillRectangle(&fillBrush, fLeft, fTop, fillW, fH);
        }
        else if (batteryLevel == 255)
        {
            // Unknown — gray question mark bar
            SolidBrush grayBrush(Color(255, 128, 128, 128));
            int mW = (int)(3 * scale);
            int mX = fLeft + (fMaxW - mW) / 2;
            gfx.FillRectangle(&grayBrush, mX, fTop, mW, fH);
        }

        SelectObject(memDC, oldBmp);
        DeleteDC(memDC);
    }

    // ── Build HICON from the 32bpp bitmap ───────────────────────
    // Use a blank mask (alpha channel in the DIB provides transparency)
    HBITMAP hMask = CreateBitmap(size, size, 1, 1, nullptr);

    ICONINFO ii = {};
    ii.fIcon    = TRUE;
    ii.hbmColor = hBmp;
    ii.hbmMask  = hMask;

    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hMask);
    DeleteObject(hBmp);

    return hIcon ? hIcon : LoadIconW(nullptr, IDI_APPLICATION);
}

} // namespace BatteryTray
