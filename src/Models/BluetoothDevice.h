#pragma once
#include <string>
#include <chrono>
#include <cstdint>

namespace BatteryTray {

enum class DeviceType { BLE, Classic };

struct BluetoothDevice {
    std::wstring name;              // e.g. "Sony WH-1000XM5"
    std::wstring deviceId;          // Windows Device ID (unique)
    uint8_t      batteryLevel = 255; // 0-100, 255 = unknown
    DeviceType   type = DeviceType::Classic;
    bool         isConnected = false;
    bool         notificationSent = false;
    std::chrono::system_clock::time_point lastUpdated;
};

} // namespace BatteryTray
