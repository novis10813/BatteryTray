#pragma once

#define IDI_APP_ICON        101
#define IDR_MAINFRAME       102

#define WM_TRAYICON         (WM_APP + 1)
#define WM_UPDATE_DEVICES   (WM_APP + 2)  // reserved for future use
#define WM_SCAN_COMPLETE    (WM_APP + 3)

// Context menu IDs
#define IDM_EXIT            1001
#define IDM_AUTOSTART       1002

// Threshold submenu (1100-1199)
#define IDM_THRESHOLD_BASE  1100
#define IDM_THRESHOLD_10    1110
#define IDM_THRESHOLD_15    1115
#define IDM_THRESHOLD_20    1120
#define IDM_THRESHOLD_25    1125
#define IDM_THRESHOLD_30    1130

// Interval submenu (1200-1299)
#define IDM_INTERVAL_BASE   1200
#define IDM_INTERVAL_1      1201
#define IDM_INTERVAL_5      1205
#define IDM_INTERVAL_10     1210
