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

void BluetoothMonitor::StartWatcher(HWND notifyHwnd)
{
    if (m_bleWatcher) return;   // already started

    using namespace winrt::Windows::Devices::Bluetooth;
    using namespace winrt::Windows::Devices::Enumeration;

    // ── BLE watcher ──────────────────────────────────────────────
    {
        auto selector = BluetoothLEDevice::GetDeviceSelectorFromConnectionStatus(
            BluetoothConnectionStatus::Connected);
        m_bleWatcher = DeviceInformation::CreateWatcher(selector);

        m_bleAddedToken = m_bleWatcher.Added(
            [this, notifyHwnd](DeviceWatcher const&, DeviceInformation const&) {
                StartScan(notifyHwnd);
            });
        m_bleRemovedToken = m_bleWatcher.Removed(
            [this, notifyHwnd](DeviceWatcher const&, DeviceInformationUpdate const&) {
                StartScan(notifyHwnd);
            });

        m_bleWatcher.Start();
    }

    // ── Classic watcher ──────────────────────────────────────────
    {
        using WinrtBTDevice = winrt::Windows::Devices::Bluetooth::BluetoothDevice;
        auto selector = WinrtBTDevice::GetDeviceSelectorFromConnectionStatus(
            BluetoothConnectionStatus::Connected);
        m_classicWatcher = DeviceInformation::CreateWatcher(selector);

        m_classicAddedToken = m_classicWatcher.Added(
            [this, notifyHwnd](DeviceWatcher const&, DeviceInformation const&) {
                StartScan(notifyHwnd);
            });
        m_classicRemovedToken = m_classicWatcher.Removed(
            [this, notifyHwnd](DeviceWatcher const&, DeviceInformationUpdate const&) {
                StartScan(notifyHwnd);
            });

        m_classicWatcher.Start();
    }
}

void BluetoothMonitor::StopWatcher()
{
    using namespace winrt::Windows::Devices::Enumeration;

    if (m_bleWatcher)
    {
        m_bleWatcher.Added(m_bleAddedToken);
        m_bleWatcher.Removed(m_bleRemovedToken);
        if (m_bleWatcher.Status() == DeviceWatcherStatus::Started ||
            m_bleWatcher.Status() == DeviceWatcherStatus::EnumerationCompleted)
        {
            m_bleWatcher.Stop();
        }
        m_bleWatcher = nullptr;
    }

    if (m_classicWatcher)
    {
        m_classicWatcher.Added(m_classicAddedToken);
        m_classicWatcher.Removed(m_classicRemovedToken);
        if (m_classicWatcher.Status() == DeviceWatcherStatus::Started ||
            m_classicWatcher.Status() == DeviceWatcherStatus::EnumerationCompleted)
        {
            m_classicWatcher.Stop();
        }
        m_classicWatcher = nullptr;
    }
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

// ── HFP battery fill via CM device node API ──────────────────────
// DEVPKEY_Bluetooth_BatteryPercent is stored on the Bluetooth HFP *service*
// device node (BTHENUM\{0000111e-0000-1000-8000-00805f9b34fb}_...) in the PnP
// registry.  WinRT DeviceInformation enumerates device *interfaces* and cannot
// see this property (returns null).  CM_Get_DevNode_PropertyW reads device node
// properties directly and succeeds.
//
// We enumerate device *nodes* (DeviceInformationKind::Device) whose instance
// ID contains the standard Bluetooth HFP service UUID (0x111E), then call
// CM_Locate_DevNodeW + CM_Get_DevNode_PropertyW on each.

void BluetoothMonitor::ScanHFPBattery(std::vector<BluetoothDevice>& devices)
{
    using namespace winrt::Windows::Devices::Enumeration;

    // For each Classic device with unknown battery, enumerate all its device
    // interfaces (default DeviceInterface kind), retrieve their device instance
    // IDs via System.Devices.DeviceInstanceId, then read the battery property
    // from each underlying device node via CM_Get_DevNode_PropertyW.
    // This replicates the exact approach confirmed working in --dump-props.
    static const winrt::hstring kDevInstKey = L"System.Devices.DeviceInstanceId";

    for (auto& dev : devices)
    {
        if (dev.batteryLevel != 255)
            continue;

        // Substring AQS query — returns all device interfaces whose display name
        // contains dev.name.  Using ~~ (contains) rather than == (exact) because
        // the WH-1000XM5 may appear as a BLE device (via ScanBLE deduplication),
        // and ~~ is confirmed to return results in --dump-props testing.
        // Type filter is intentionally omitted: even if the device was catalogued
        // as BLE, its HFP service node still holds the battery property.
        std::wstring selector = L"System.ItemNameDisplay:~~\"" + dev.name + L"\"";
        auto infos = DeviceInformation::FindAllAsync(
            winrt::hstring(selector),
            winrt::single_threaded_vector(std::vector<winrt::hstring>{ kDevInstKey })
        ).get();

        for (const auto& info : infos)
        {
            try
            {
                auto props = info.Properties();
                if (!props.HasKey(kDevInstKey)) continue;
                auto v = props.Lookup(kDevInstKey);
                if (!v) continue;

                std::wstring devInstId;
                try { devInstId = std::wstring(winrt::unbox_value<winrt::hstring>(v)); }
                catch (...) { continue; }

                DEVINST devInst = 0;
                if (CM_Locate_DevNodeW(&devInst, devInstId.data(),
                                       CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS)
                    continue;

                DEVPROPTYPE propType = 0;
                BYTE buf[8] = {};
                ULONG bufLen = sizeof(buf);
                CONFIGRET cr = CM_Get_DevNode_PropertyW(
                    devInst, &DEVPKEY_Bluetooth_BatteryPercent,
                    &propType, buf, &bufLen, 0);
                if (cr == CR_SUCCESS && propType == DEVPROP_TYPE_BYTE)
                {
                    dev.batteryLevel = buf[0];
                    break;  // found battery, stop iterating interfaces
                }
            }
            catch (...) {}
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

    // ── HFP AG node diagnostic ───────────────────────────────────
    printf("=== HFP AG nodes (loose — no InterfaceEnabled filter) ===\n");
    {
        auto hfpLoose = DeviceInformation::FindAllAsync(
            L"System.ItemNameDisplay:~~\"Hands-Free AG\"",
            winrt::single_threaded_vector(std::vector<winrt::hstring>{ kKeys[0] })
        ).get();
        if (hfpLoose.Size() == 0) {
            printf("  (none found)\n");
        }
        for (const auto& d : hfpLoose) {
            auto props = d.Properties();
            std::string val = "(missing)";
            if (props.HasKey(kKeys[0])) {
                auto v = props.Lookup(kKeys[0]);
                val = describeValue(v);
            }
            printf("  [HFP-loose] %ls  battery=%s\n", d.Name().c_str(), val.c_str());
        }
    }

    printf("=== HFP AG nodes (tight — InterfaceEnabled:=true) ===\n");
    {
        auto hfpTight = DeviceInformation::FindAllAsync(
            L"System.ItemNameDisplay:~~\"Hands-Free AG\" AND System.Devices.InterfaceEnabled:=System.StructuredQueryType.Boolean#True",
            winrt::single_threaded_vector(std::vector<winrt::hstring>{ kKeys[0] })
        ).get();
        if (hfpTight.Size() == 0) {
            printf("  (none found)\n");
        }
        for (const auto& d : hfpTight) {
            auto props = d.Properties();
            std::string val = "(missing)";
            if (props.HasKey(kKeys[0])) {
                auto v = props.Lookup(kKeys[0]);
                val = describeValue(v);
            }
            printf("  [HFP-tight] %ls  battery=%s\n", d.Name().c_str(), val.c_str());
        }
    }
    printf("\n");

    // ── ALL device nodes containing device name ───────────────────
    // Find every device node with "WH-1000XM5" to locate which node
    // Windows Settings uses for battery display.
    printf("=== All device nodes containing 'WH-1000XM5' ===\n");
    {
        std::vector<winrt::hstring> allKeys(std::begin(kKeys), std::end(kKeys));
        auto allNodes = DeviceInformation::FindAllAsync(
            L"System.ItemNameDisplay:~~\"WH-1000XM5\"",
            winrt::single_threaded_vector(std::move(allKeys))
        ).get();
        if (allNodes.Size() == 0) {
            printf("  (none found)\n");
        }
        for (const auto& d : allNodes) {
            printf("  [node] %ls\n", d.Name().c_str());
            printf("         id=%ls\n", d.Id().c_str());
            auto props = d.Properties();
            for (const auto& key : kKeys) {
                std::string val = "(missing)";
                if (props.HasKey(key)) {
                    auto v = props.Lookup(key);
                    val = describeValue(v);
                }
                if (val != "(missing)" && val != "(null)")
                    printf("         %-50ls = %s  <-- HAS VALUE\n", key.c_str(), val.c_str());
                else
                    printf("         %-50ls = %s\n", key.c_str(), val.c_str());
            }
        }
    }
    printf("\n");

    // ── CM device node battery query ──────────────────────────────────
    // DeviceInformation enumerates device *interfaces*; the CM API reads
    // device *node* properties directly from the PnP registry.  If WinRT
    // returns (null) but CM returns a real value, the property only lives
    // on the node and must be read via CM_Get_DevNode_PropertyW.
    printf("=== CM_Get_DevNode_PropertyW battery for 'WH-1000XM5' nodes ===\n");
    {
        static const winrt::hstring kDevInstKey = L"System.Devices.DeviceInstanceId";

        auto cmNodes = DeviceInformation::FindAllAsync(
            L"System.ItemNameDisplay:~~\"WH-1000XM5\"",
            winrt::single_threaded_vector(std::vector<winrt::hstring>{ kDevInstKey })
        ).get();

        for (const auto& d : cmNodes) {
            auto props = d.Properties();
            std::wstring devInstId;
            if (props.HasKey(kDevInstKey)) {
                auto v = props.Lookup(kDevInstKey);
                if (v) try { devInstId = std::wstring(winrt::unbox_value<winrt::hstring>(v)); } catch (...) {}
            }
            if (devInstId.empty()) {
                printf("  [CM] %-50ls  (no DeviceInstanceId)\n", d.Name().c_str());
                continue;
            }

            DEVINST devInst = 0;
            CONFIGRET cr = CM_Locate_DevNodeW(&devInst, devInstId.data(), CM_LOCATE_DEVNODE_NORMAL);
            if (cr != CR_SUCCESS) {
                printf("  [CM] %-50ls  CM_Locate failed 0x%08X\n",
                       d.Name().c_str(), (unsigned)cr);
                continue;
            }

            DEVPROPTYPE propType = 0;
            BYTE buf[8] = {};
            ULONG bufLen = sizeof(buf);
            cr = CM_Get_DevNode_PropertyW(devInst, &DEVPKEY_Bluetooth_BatteryPercent,
                                          &propType, buf, &bufLen, 0);
            if (cr == CR_SUCCESS && propType == DEVPROP_TYPE_BYTE) {
                printf("  [CM] %-40ls  battery=uint8:%u  <-- HAS VALUE\n         id=%ls\n",
                       d.Name().c_str(), (unsigned)buf[0], devInstId.c_str());
            } else if (cr == CR_SUCCESS) {
                printf("  [CM] %-40ls  battery found type=0x%08X raw=%u\n         id=%ls\n",
                       d.Name().c_str(), (unsigned)propType, (unsigned)buf[0], devInstId.c_str());
            } else {
                // Only print id for "no such value" entries that are not blank-named
                if (!d.Name().empty())
                    printf("  [CM] %-40ls  battery=(%s)\n",
                           d.Name().c_str(),
                           cr == CR_NO_SUCH_VALUE ? "no such value" : "CM error");
            }
        }
    }
    printf("\n");
}

} // namespace BatteryTray
