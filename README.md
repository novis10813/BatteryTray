# BatteryTray

Windows 11 system tray app that monitors Bluetooth device battery levels.

## Features

- System tray icon showing lowest battery level among connected devices
- Left-click flyout listing all Bluetooth devices with battery bars
- Right-click settings menu (low battery threshold, scan interval, autostart)
- Supports both BLE (GATT Battery Service) and Classic Bluetooth devices
- Windows 11 styled UI with rounded corners and dark/light theme detection

## Build

**Requirements:** Visual Studio 2022, CMake 3.20+, Windows SDK 10.0.22000+, NuGet

```
cmake -B build
cmake --build build --config Release
```

Output: `build\Release\BatteryTray.exe`

## Architecture

- `TrayIcon` — wraps `Shell_NotifyIcon`, handles add/update/delete
- `BluetoothMonitor` — scans BLE (WinRT GATT) and Classic (SetupDi) devices
- `DeviceFlyout` — popup window with device list, GDI-rendered
- `SettingsMenu` — Win32 context menu, persists settings to registry
- `DynamicIcon` — GDI+ renders battery percentage into HICON
- `NotificationManager` — low battery toast notifications

## RoadMap

### Known Limitation — Approach A (current)

Scan currently runs on a new detached `std::thread` per timer tick. This works
correctly but creates a new OS thread each scan cycle (typically every 1–10 minutes).

### Approach C — Persistent Scan Thread (planned)

Replace per-tick thread spawning with a single long-lived background thread
that owns the MTA apartment for the lifetime of the process:

- Thread sleeps on a Win32 manual-reset event (`HANDLE`)
- `OnTimer` calls `SetEvent(hScanEvent)` instead of spawning a thread
- Thread wakes, scans, posts `WM_SCAN_COMPLETE`, resets event, sleeps again
- Benefits: no thread-creation overhead per scan, cleaner lifetime management,
  easier to add cancellation support (second event for shutdown)

Migration from Approach A is straightforward: only `BluetoothMonitor::StartScan()`
internals change; the `WM_SCAN_COMPLETE` / `GetDevices()` interface stays identical.
