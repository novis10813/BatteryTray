#include "pch.h"
#include "BluetoothMonitor.h"

// DEVPKEY for Bluetooth device battery percentage
// {104EA319-6EE2-4701-BD47-8DDBF425BBE5} pid 2
DEFINE_DEVPROPKEY(DEVPKEY_Bluetooth_BatteryPercent,
    0x104EA319, 0x6EE2, 0x4701,
    0xBD, 0x47, 0x8D, 0xDB, 0xF4, 0x25, 0xBB, 0xE5,
    2);

namespace BatteryTray {

// ── Public ──────────────────────────────────────────────────────

void BluetoothMonitor::ScanDevices()
{
    m_devices.clear();

    try { ScanBLE(); }
    catch (...) { /* BLE scan failed — continue */ }

    try { ScanClassic(); }
    catch (...) { /* Classic scan failed — continue */ }

    // Stamp every device with the current time
    auto now = std::chrono::system_clock::now();
    for (auto& dev : m_devices)
        dev.lastUpdated = now;
}

std::vector<BluetoothDevice>& BluetoothMonitor::GetDevices()
{
    return m_devices;
}

// ── BLE scan (C++/WinRT) ────────────────────────────────────────

void BluetoothMonitor::ScanBLE()
{
    using namespace winrt::Windows::Devices::Bluetooth;
    using namespace winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
    using namespace winrt::Windows::Devices::Enumeration;

    auto selector = BluetoothLEDevice::GetDeviceSelectorFromConnectionStatus(
        BluetoothConnectionStatus::Connected);

    auto deviceInfos = DeviceInformation::FindAllAsync(selector).get();

    for (const auto& deviceInfo : deviceInfos) {
        try {
            auto bleDevice = BluetoothLEDevice::FromIdAsync(deviceInfo.Id()).get();
            if (!bleDevice) continue;

            BluetoothDevice entry{};
            entry.name        = std::wstring(bleDevice.Name());
            entry.deviceId    = std::wstring(deviceInfo.Id());
            entry.type        = DeviceType::BLE;
            entry.isConnected = true;

            // Attempt to read the battery level via GATT Battery Service
            auto servicesResult = bleDevice.GetGattServicesForUuidAsync(
                GattServiceUuids::Battery()).get();

            if (servicesResult.Status() == GattCommunicationStatus::Success &&
                servicesResult.Services().Size() > 0)
            {
                auto batteryService = servicesResult.Services().GetAt(0);

                auto charsResult = batteryService.GetCharacteristicsForUuidAsync(
                    GattCharacteristicUuids::BatteryLevel()).get();

                if (charsResult.Status() == GattCommunicationStatus::Success &&
                    charsResult.Characteristics().Size() > 0)
                {
                    auto characteristic = charsResult.Characteristics().GetAt(0);
                    auto readResult = characteristic.ReadValueAsync().get();

                    if (readResult.Status() == GattCommunicationStatus::Success) {
                        auto buffer = readResult.Value();
                        if (buffer && buffer.Length() > 0) {
                            auto reader = winrt::Windows::Storage::Streams::DataReader::FromBuffer(buffer);
                            entry.batteryLevel = reader.ReadByte();
                        }
                    }
                }
            }

            m_devices.push_back(std::move(entry));
        }
        catch (...) {
            // Individual device failure — skip and continue
        }
    }
}

// ── Classic scan (SetupDi API) ──────────────────────────────────

void BluetoothMonitor::ScanClassic()
{
    HDEVINFO hDevInfo = SetupDiGetClassDevsW(
        &GUID_DEVCLASS_BLUETOOTH, nullptr, nullptr, DIGCF_PRESENT);

    if (hDevInfo == INVALID_HANDLE_VALUE) return;

    SP_DEVINFO_DATA devInfoData{};
    devInfoData.cbSize = sizeof(devInfoData);

    for (DWORD idx = 0; SetupDiEnumDeviceInfo(hDevInfo, idx, &devInfoData); ++idx) {
        try {
            // ── Friendly name ──────────────────────────────────
            DEVPROPTYPE propType = 0;
            DWORD requiredSize   = 0;
            wchar_t nameBuf[256] = {};

            if (!SetupDiGetDevicePropertyW(hDevInfo, &devInfoData,
                    &DEVPKEY_Device_FriendlyName, &propType,
                    reinterpret_cast<PBYTE>(nameBuf), sizeof(nameBuf),
                    &requiredSize, 0))
            {
                continue; // No friendly name — skip
            }

            std::wstring deviceName(nameBuf);

            // ── Device Instance ID ─────────────────────────────
            wchar_t instanceId[256] = {};
            if (!SetupDiGetDeviceInstanceIdW(hDevInfo, &devInfoData,
                    instanceId, _countof(instanceId), nullptr))
            {
                continue;
            }

            std::wstring deviceId(instanceId);

            // ── Deduplicate: skip if a BLE device with the same name exists ─
            bool duplicate = false;
            for (const auto& existing : m_devices) {
                if (existing.name == deviceName) {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate) continue;

            BluetoothDevice entry{};
            entry.name        = std::move(deviceName);
            entry.deviceId    = std::move(deviceId);
            entry.type        = DeviceType::Classic;
            entry.isConnected = false;

            // ── Check if device is present/connected ───────────
            {
                DWORD status = 0, problem = 0;
                if (CM_Get_DevNode_Status(&status, &problem,
                        devInfoData.DevInst, 0) == CR_SUCCESS)
                {
                    // DN_STARTED means the device is currently active
                    entry.isConnected = (status & DN_STARTED) != 0;
                }
            }

            // ── Battery level via Bluetooth DEVPKEY ────────────
            {
                BYTE batteryBuf[4] = {};
                DEVPROPTYPE battPropType = 0;
                DWORD battSize = 0;

                if (SetupDiGetDevicePropertyW(hDevInfo, &devInfoData,
                        &DEVPKEY_Bluetooth_BatteryPercent, &battPropType,
                        batteryBuf, sizeof(batteryBuf),
                        &battSize, 0))
                {
                    entry.batteryLevel = batteryBuf[0];
                }
            }

            m_devices.push_back(std::move(entry));
        }
        catch (...) {
            // Individual device failure — skip and continue
        }
    }

    SetupDiDestroyDeviceInfoList(hDevInfo);
}

} // namespace BatteryTray
