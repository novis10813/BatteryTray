#include "pch.h"
#include "NotificationManager.h"

#include <sstream>

using namespace winrt::Windows::UI::Notifications;
using namespace winrt::Windows::Data::Xml::Dom;

namespace BatteryTray {

NotificationManager::NotificationManager()
    : m_appId(L"BatteryTray")
{
}

void NotificationManager::CheckAndNotify(std::vector<BluetoothDevice>& devices, int threshold)
{
    for (auto& device : devices) {
        if (device.batteryLevel <= threshold
            && device.batteryLevel != 255
            && !device.notificationSent) {
            SendToast(device);
            device.notificationSent = true;
        } else if (device.batteryLevel > threshold) {
            device.notificationSent = false;
        }
    }
}

void NotificationManager::SendToast(const BluetoothDevice& device)
{
    try {
        std::wostringstream xml;
        xml << L"<toast>"
            << L"<visual>"
            << L"<binding template=\"ToastGeneric\">"
            << L"<text>低電量警告</text>"
            << L"<text>" << device.name << L" 電量剩餘 " << static_cast<int>(device.batteryLevel) << L"%</text>"
            << L"</binding>"
            << L"</visual>"
            << L"</toast>";

        XmlDocument doc;
        doc.LoadXml(xml.str());

        ToastNotification toast{ doc };
        auto notifier = ToastNotificationManager::CreateToastNotifier(m_appId);
        notifier.Show(toast);
    } catch (...) {
        // Toast notification may fail on some systems (e.g. missing AUMID registration,
        // older Windows builds, or notification settings disabled). Silently ignore.
    }
}

} // namespace BatteryTray
