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
- `BluetoothMonitor` — scans BLE (WinRT GATT) and Classic (SetupDi) devices; watches for connect/disconnect via DeviceWatcher
- `DeviceFlyout` — popup window with device list, GDI-rendered
- `SettingsMenu` — Win32 context menu, persists settings to registry
- `DynamicIcon` — GDI+ renders battery percentage into HICON
- `NotificationManager` — low battery toast notifications

## How It Works

### Startup

```mermaid
flowchart TD
    Start["wWinMain()"] --> Mutex["CreateMutex\n(single instance guard)"]
    Mutex --> Init["WinRT init STA\nGDI+ startup\nSettings::Load()"]
    Init --> HWND["RegisterClass + CreateWindowEx\n(HWND_MESSAGE hidden window)"]
    HWND --> Modules["Init modules:\nTrayIcon · BluetoothMonitor\nSettingsMenu · NotificationManager"]
    Modules --> First["PostMessage(WM_TIMER)\n(first scan, no delay)"]
    First --> Timer["SetTimer(interval × 60 s)\n(periodic scans)"]
    Timer --> Loop["Win32 message loop\nGetMessage / Dispatch"]
```

### Scan Cycle

掃描可由兩種來源觸發：
- **定時器**（`WM_TIMER`）：定期更新電量數值（HFP 電量需靠輪詢）
- **DeviceWatcher**：設備連線/斷線時立即觸發，無須等待 timer tick

在獨立的背景執行緒（MTA）執行，結果透過 `WM_SCAN_COMPLETE` 回傳主執行緒。

```mermaid
sequenceDiagram
    participant W  as DeviceWatcher
    participant T  as WM_TIMER
    participant M  as Main thread (STA)
    participant BT as BluetoothMonitor
    participant BG as Background thread (MTA)
    participant OS as WinRT / CM APIs

    W-->>BT: Added / Removed (device connect/disconnect)
    BT->>BT: StartScan(hwnd) [from watcher callback, thread-safe]
    T->>M: WM_TIMER fires (periodic battery poll)
    M->>BT: StartScan(hwnd) [from OnTimer]
    BT->>BT: m_scanning.exchange(true)<br/>(skip if already running)
    BT->>BG: std::thread(...).detach()

    BG->>OS: ScanBLE()
    BG->>OS: ScanClassic()
    Note over BG,OS: ScanClassic calls ScanHFPBattery internally
    BG->>BG: lock_guard → m_devices = fresh results
    BG->>M: PostMessage(WM_SCAN_COMPLETE)
    BG->>BT: m_scanning = false

    M->>BT: GetDevices() — mutex-protected read
    M->>M: DynamicIcon::Create(minLevel)
    M->>M: TrayIcon::Update(icon, tooltip)
    M->>M: NotificationManager::CheckAndNotify()
    M->>M: DeviceFlyout::UpdateDevices() [if visible]
```

### Battery Source Resolution

取得電量的路徑依裝置類型而異。Classic BT 裝置的電量通常不在 WinRT 的裝置節點上，需要繞到 HFP 服務節點，用 CM API 直接讀取。

```mermaid
flowchart TD
    Enum["裝置枚舉"] --> BLE{BLE 裝置?}

    BLE -->|是| GATT["ScanBLE\nGATT Battery Service\nUUID 0x180F"]
    GATT --> GATTok{讀取成功?}
    GATTok -->|是| BLEval["batteryLevel = GATT 值"]
    GATTok -->|否| Unk1["batteryLevel = 255"]

    BLE -->|否| Classic["ScanClassic\nWinRT DeviceInformation\nDEVPKEY_Bluetooth_BatteryPercent"]
    Classic --> Dedup{"同名 BLE 裝置\n已存在?"}
    Dedup -->|是| Skip["略過 (dedup)"]
    Dedup -->|否| ClassicVal{電量有值?}
    ClassicVal -->|是| Cval["batteryLevel = WinRT 值"]
    ClassicVal -->|否| Unk2["batteryLevel = 255"]

    Unk1 --> HFP
    Unk2 --> HFP["ScanHFPBattery\n對 batteryLevel==255 的裝置\n按名稱枚舉所有裝置介面"]
    HFP --> CM["取得 System.Devices.DeviceInstanceId\nCM_Locate_DevNodeW\nCM_Get_DevNode_PropertyW"]
    CM --> CMok{CR_SUCCESS &&\nDEVPROP_TYPE_BYTE?}
    CMok -->|是| CMval["batteryLevel = CM 值"]
    CMok -->|否| Still255["batteryLevel = 255 (N/A)"]

    BLEval --> Out["加入結果清單"]
    Cval   --> Out
    CMval  --> Out
    Still255 --> Out
```

### User Interactions

```mermaid
flowchart LR
    User -->|左鍵點擊托盤圖示| Toggle["DeviceFlyout::Toggle()\n於工作列附近顯示/隱藏 popup"]
    User -->|右鍵點擊托盤圖示| Menu["SettingsMenu::Show()\nWin32 context menu"]
    Menu -->|WM_COMMAND| Cmd["更新 threshold / interval / autostart\n重設 SetTimer"]
    Toggle -->|失焦 WM_ACTIVATE| Hide["DeviceFlyout::Hide()"]
```

## RoadMap

### Approach B — DeviceWatcher 即時連線偵測 (implemented)

BLE 與 Classic BT 各設置一個 `DeviceWatcher`，監聽 `ConnectionStatus == Connected` 的設備。
設備連線/斷線時 `Added`/`Removed` callback 立即呼叫 `StartScan()`，不需等待 timer tick。

HFP 電量（`DEVPKEY_Bluetooth_BatteryPercent` on CM device node）無法透過 WinRT 事件偵測，
仍靠 timer polling 定期更新。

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
