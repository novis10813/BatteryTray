#pragma once
#include "Models/BluetoothDevice.h"
#include <vector>

namespace BatteryTray {

class BluetoothMonitor {
public:
    void ScanDevices();
    std::vector<BluetoothDevice>& GetDevices();

private:
    void ScanBLE();
    void ScanClassic();

    std::vector<BluetoothDevice> m_devices;
};

} // namespace BatteryTray
