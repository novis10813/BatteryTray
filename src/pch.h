#pragma once

// ── Windows SDK ─────────────────────────────────────────────────
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <setupapi.h>
#include <bluetoothapis.h>
#include <devguid.h>
#include <initguid.h>  // Must precede devpkey.h so DEFINE_DEVPROPKEY emits definitions
#include <devpkey.h>
#include <cfgmgr32.h>
#include <gdiplus.h>

// ── C++ Standard Library ────────────────────────────────────────
#include <string>
#include <vector>
#include <memory>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <algorithm>

// ── C++/WinRT ───────────────────────────────────────────────────
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Notifications.h>
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.UI.ViewManagement.h>

// ── GDI+ namespace ──────────────────────────────────────────────
#pragma comment(lib, "gdiplus.lib")

// ── Link pragmas for convenience ────────────────────────────────
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "bluetoothapis.lib")
#pragma comment(lib, "cfgmgr32.lib")
