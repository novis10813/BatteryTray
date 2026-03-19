#pragma once
#include "Models/BluetoothDevice.h"
#include <vector>

namespace BatteryTray {

class NotificationManager {
public:
    NotificationManager();

    void CheckAndNotify(std::vector<BluetoothDevice>& devices, int threshold);

private:
    void SendToast(const BluetoothDevice& device);

    std::wstring m_appId;
};

} // namespace BatteryTray
