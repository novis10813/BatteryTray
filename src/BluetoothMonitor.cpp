#include "pch.h"
#include "BluetoothMonitor.h"
#include "../resources/resource.h"

// DEVPKEY for Bluetooth device battery percentage
// {104EA319-6EE2-4701-BD47-8DDBF425BBE5} pid 2
DEFINE_DEVPROPKEY(DEVPKEY_Bluetooth_BatteryPercent,
    0x104EA319, 0x6EE2, 0x4701,
    0xBD, 0x47, 0x8D, 0xDB, 0xF4, 0x25, 0xBB, 0xE5,
    2);

namespace {
    // WinRT DeviceInformation property bag key for DEVPKEY_Bluetooth_BatteryPercent
    const winrt::hstring kBtBatteryPropKey = L"{104ea319-6ee2-4701-bd47-8ddbf425bbe5} 2";
}

namespace BatteryTray {

// ── Public ──────────────────────────────────────────────────────

void BluetoothMonitor::StartScan(HWND notifyHwnd)
{
    // Skip if already scanning (exchange returns old value)
    if (m_scanning.exchange(true)) return;

    std::thread([this, notifyHwnd]() {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);

        std::vector<BluetoothDevice> fresh;
        try { ScanBLE(fresh); }     catch (...) {}
        try { ScanClassic(fresh); } catch (...) {}

        auto now = std::chrono::system_clock::now();
        for (auto& dev : fresh)
            dev.lastUpdated = now;

        {
            std::lock_guard lock(m_mutex);
            m_devices = std::move(fresh);
        }

        // Post before clearing the flag: main thread sees m_scanning==true while
        // processing WM_SCAN_COMPLETE, preventing a concurrent timer tick from
        // spawning a second scan thread before this one's results are consumed.
        PostMessageW(notifyHwnd, WM_SCAN_COMPLETE, 0, 0);
        m_scanning = false;
        // Do NOT call winrt::uninit_apartment() — COM is uninitialised automatically when the thread exits.
    }).detach();
}

std::vector<BluetoothDevice> BluetoothMonitor::GetDevices() const
{
    std::lock_guard lock(m_mutex);
    return m_devices;
}

// ── BLE scan (C++/WinRT) ────────────────────────────────────────

void BluetoothMonitor::ScanBLE(std::vector<BluetoothDevice>& out)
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

            out.push_back(std::move(entry));
        }
        catch (...) {
            // Individual device failure — skip and continue
        }
    }
}

// ── Classic scan (WinRT) ─────────────────────────────────────────
// Uses BluetoothDevice::GetDeviceSelectorFromConnectionStatus so that
// only genuinely-connected devices are enumerated, matching ScanBLE.
// DN_STARTED (SetupDi) is unreliable: Windows leaves it set after a
// device powers off until an explicit disconnect event arrives.

void BluetoothMonitor::ScanClassic(std::vector<BluetoothDevice>& out)
{
    using WinrtBTDevice = winrt::Windows::Devices::Bluetooth::BluetoothDevice;
    using namespace winrt::Windows::Devices::Bluetooth;
    using namespace winrt::Windows::Devices::Enumeration;

    auto selector = WinrtBTDevice::GetDeviceSelectorFromConnectionStatus(
        BluetoothConnectionStatus::Connected);

    // Request DEVPKEY_Bluetooth_BatteryPercent alongside the query
    auto deviceInfos = DeviceInformation::FindAllAsync(
        selector,
        winrt::single_threaded_vector(std::vector<winrt::hstring>{ kBtBatteryPropKey })
    ).get();

    for (const auto& deviceInfo : deviceInfos)
    {
        try
        {
            std::wstring deviceName(deviceInfo.Name());

            // Deduplicate: skip if a BLE device with the same name exists
            bool duplicate = false;
            for (const auto& existing : out) {
                if (existing.name == deviceName) { duplicate = true; break; }
            }
            if (duplicate) continue;

            BluetoothDevice entry{};
            entry.name        = std::move(deviceName);
            entry.deviceId    = std::wstring(deviceInfo.Id());
            entry.type        = DeviceType::Classic;
            entry.isConnected = true;  // Filtered at query time

            // Battery level via DEVPKEY_Bluetooth_BatteryPercent
            auto props = deviceInfo.Properties();
            if (props.HasKey(kBtBatteryPropKey))
            {
                auto val = props.Lookup(kBtBatteryPropKey);
                if (val) entry.batteryLevel = winrt::unbox_value<uint8_t>(val);
            }

            out.push_back(std::move(entry));
        }
        catch (...) {
            // Individual device failure — skip and continue
        }
    }

    // Battery levels for most Classic BT devices (e.g. Sony WH-1000XM5) are
    // NOT on the BluetoothDevice node — they live on the HFP AG child node.
    // Attempt to fill them in from there.
    ScanHFPBattery(out);
}

// ── HFP AG battery fill ──────────────────────────────────────────
// The Windows HFP driver (BthHFEnum.sys) writes DEVPKEY_Bluetooth_BatteryPercent
// on the "* Hands-Free AG" PnP child node — NOT on the top-level BluetoothDevice
// node.  This helper queries those child nodes and fills in the battery level for
// any matching Classic BT device that currently has batteryLevel == 255 (unknown).

void BluetoothMonitor::ScanHFPBattery(std::vector<BluetoothDevice>& devices)
{
    using namespace winrt::Windows::Devices::Enumeration;

    static const std::wstring kSuffix = L" Hands-Free AG";

    // AQS: connected device nodes whose display name contains "Hands-Free AG"
    auto hfpInfos = DeviceInformation::FindAllAsync(
        L"System.ItemNameDisplay:~~\"Hands-Free AG\" AND System.Devices.InterfaceEnabled:=System.StructuredQueryType.Boolean#True",
        winrt::single_threaded_vector(std::vector<winrt::hstring>{ kBtBatteryPropKey })
    ).get();

    for (const auto& hfpInfo : hfpInfos)
    {
        try
        {
            std::wstring fullName(hfpInfo.Name());

            // Strip " Hands-Free AG" suffix → base device name
            if (fullName.size() <= kSuffix.size()) continue;
            if (fullName.rfind(kSuffix) != fullName.size() - kSuffix.size()) continue;
            std::wstring baseName = fullName.substr(0, fullName.size() - kSuffix.size());

            // Find matching Classic BT device with unknown battery and fill it in
            for (auto& dev : devices)
            {
                if (dev.type == DeviceType::Classic &&
                    dev.name == baseName &&
                    dev.batteryLevel == 255)
                {
                    auto props = hfpInfo.Properties();
                    if (props.HasKey(kBtBatteryPropKey))
                    {
                        auto val = props.Lookup(kBtBatteryPropKey);
                        if (val) dev.batteryLevel = winrt::unbox_value<uint8_t>(val);
                    }
                    break;
                }
            }
        }
        catch (...)
        {
            // Individual node failure — skip and continue
        }
    }
}

void BluetoothMonitor::DumpClassicProps()
{
    using WinrtBTDevice = winrt::Windows::Devices::Bluetooth::BluetoothDevice;
    using namespace winrt::Windows::Devices::Bluetooth;
    using namespace winrt::Windows::Devices::Enumeration;

    // All battery-related property keys to probe
    static const winrt::hstring kKeys[] = {
        L"{104ea319-6ee2-4701-bd47-8ddbf425bbe5} 2",   // DEVPKEY_Bluetooth_BatteryPercent
        L"{49cd1f76-5626-4b17-a4e8-18b4aa1a2213} 2",   // PKEY_Devices_BatteryLife
        L"{49cd1f76-5626-4b17-a4e8-18b4aa1a2213} 8",   // PKEY_Devices_BatteryPlusCharging
        L"{49cd1f76-5626-4b17-a4e8-18b4aa1a2213} 9",   // PKEY_Devices_BatteryPlusChargingVar
    };

    auto selector = WinrtBTDevice::GetDeviceSelectorFromConnectionStatus(
        BluetoothConnectionStatus::Connected);

    std::vector<winrt::hstring> reqKeys(std::begin(kKeys), std::end(kKeys));
    auto deviceInfos = DeviceInformation::FindAllAsync(
        selector,
        winrt::single_threaded_vector(std::move(reqKeys))
    ).get();

    if (deviceInfos.Size() == 0) {
        printf("[DumpProps] No connected Classic BT devices found.\n");
        return;
    }

    // Helper: try to extract a printable string from a boxed IInspectable
    auto describeValue = [](winrt::Windows::Foundation::IInspectable const& val) -> std::string {
        if (!val) return "(null)";
        try { return "uint8:  " + std::to_string(winrt::unbox_value<uint8_t>(val)); }  catch (...) {}
        try { return "uint32: " + std::to_string(winrt::unbox_value<uint32_t>(val)); } catch (...) {}
        try { return "int32:  " + std::to_string(winrt::unbox_value<int32_t>(val)); }  catch (...) {}
        try { return "bool:   " + std::string(winrt::unbox_value<bool>(val) ? "true" : "false"); } catch (...) {}
        try { return "str:    " + winrt::to_string(winrt::unbox_value<winrt::hstring>(val)); } catch (...) {}
        try { return "(unknown type: " + winrt::to_string(winrt::get_class_name(val)) + ")"; } catch (...) {}
        return "(unreadable)";
    };

    for (const auto& deviceInfo : deviceInfos) {
        printf("\n[Classic] %ls\n", deviceInfo.Name().c_str());
        auto props = deviceInfo.Properties();
        for (const auto& key : kKeys) {
            std::string val = "(missing)";
            if (props.HasKey(key)) {
                auto v = props.Lookup(key);
                val = describeValue(v);
            }
            printf("  %-50ls = %s\n", key.c_str(), val.c_str());
        }
    }
    printf("\n");
}

} // namespace BatteryTray
