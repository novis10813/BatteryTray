#pragma once

#include <windows.h>
#include <cstdint>

namespace BatteryTray {

class DynamicIcon {
public:
    DynamicIcon() = delete;

    // Creates a 16x16 battery icon. Caller must call DestroyIcon() on the result.
    //   batteryLevel 0-100  : fill proportional to level
    //   batteryLevel 255    : unknown (gray empty battery)
    static HICON Create(uint8_t batteryLevel);
};

} // namespace BatteryTray
