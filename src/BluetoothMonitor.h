#pragma once

#include "pch.h"
#include "Models/BluetoothDevice.h"
#include <vector>
#include <mutex>
#include <atomic>

namespace BatteryTray {

class BluetoothMonitor {
public:
    // Non-blocking: starts scan on a background thread.
    // Posts WM_SCAN_COMPLETE to notifyHwnd when done.
    // If a scan is already running, this call is a no-op.
    void StartScan(HWND notifyHwnd);

    // Diagnostic: prints all known battery-related DeviceInformation properties
    // for every connected Classic BT device. Writes to stdout (caller must
    // AllocConsole + redirect stdout first). Runs synchronously — call from MTA.
    void DumpClassicProps();

    // Returns a snapshot copy of the last completed scan results.
    // Safe to call from any thread.
    std::vector<BluetoothDevice> GetDevices() const;

private:
    mutable std::mutex           m_mutex;
    std::vector<BluetoothDevice> m_devices;
    std::atomic<bool>            m_scanning{ false };

    // Internal helpers — called from background thread only.
    // Both append into the provided `out` vector.
    void ScanBLE(std::vector<BluetoothDevice>& out);
    void ScanClassic(std::vector<BluetoothDevice>& out);

    // Fills battery levels for Classic BT devices by querying their
    // "* Hands-Free AG" HFP child nodes, where Windows stores
    // DEVPKEY_Bluetooth_BatteryPercent after an HFP connection.
    void ScanHFPBattery(std::vector<BluetoothDevice>& devices);
};

} // namespace BatteryTray
