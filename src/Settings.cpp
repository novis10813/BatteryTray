#include "pch.h"
#include "Settings.h"
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace {
    constexpr wchar_t kRegistryRunKey[] =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    constexpr wchar_t kAppName[] = L"BatteryTray";
    constexpr char kJsonThreshold[]       = "threshold";
    constexpr char kJsonIntervalMinutes[] = "intervalMinutes";
    constexpr char kJsonAutoStart[]       = "autoStart";
}

namespace BatteryTray {

// ---------------------------------------------------------------------------
// Singleton
// ---------------------------------------------------------------------------

Settings& Settings::Instance()
{
    static Settings instance;
    return instance;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

std::wstring Settings::GetSettingsPath() const
{
    PWSTR appDataPath = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appDataPath)))
    {
        std::filesystem::path dir(appDataPath);
        CoTaskMemFree(appDataPath);
        dir /= L"BatteryTray";
        return (dir / L"settings.json").wstring();
    }
    // Fallback: should not normally happen.
    return L"settings.json";
}

// ---------------------------------------------------------------------------
// Load / Save
// ---------------------------------------------------------------------------

void Settings::Load()
{
    std::wstring path = GetSettingsPath();
    std::ifstream file(path);
    if (!file.is_open())
        return; // first run — use defaults

    try
    {
        json j = json::parse(file);

        if (j.contains(kJsonThreshold) && j[kJsonThreshold].is_number_integer())
        {
            int v = j[kJsonThreshold].get<int>();
            m_threshold = std::clamp(v, ThresholdMin, ThresholdMax);
        }
        if (j.contains(kJsonIntervalMinutes) && j[kJsonIntervalMinutes].is_number_integer())
        {
            int v = j[kJsonIntervalMinutes].get<int>();
            m_intervalMinutes = std::clamp(v, IntervalMin, IntervalMax);
        }
        if (j.contains(kJsonAutoStart) && j[kJsonAutoStart].is_boolean())
        {
            m_autoStart = j[kJsonAutoStart].get<bool>();
        }
    }
    catch (const json::exception&)
    {
        // Malformed file — keep defaults.
    }
}

void Settings::Save()
{
    std::wstring path = GetSettingsPath();

    // Ensure the directory exists.
    std::filesystem::path dir = std::filesystem::path(path).parent_path();
    std::filesystem::create_directories(dir);

    json j;
    j[kJsonThreshold]       = m_threshold;
    j[kJsonIntervalMinutes] = m_intervalMinutes;
    j[kJsonAutoStart]       = m_autoStart;

    std::ofstream file(path);
    if (file.is_open())
    {
        file << j.dump(4);
    }
}

// ---------------------------------------------------------------------------
// Setters
// ---------------------------------------------------------------------------

void Settings::SetThreshold(int value)
{
    m_threshold = std::clamp(value, ThresholdMin, ThresholdMax);
}

void Settings::SetIntervalMinutes(int value)
{
    m_intervalMinutes = std::clamp(value, IntervalMin, IntervalMax);
}

void Settings::SetAutoStart(bool value)
{
    m_autoStart = value;

    HKEY hKey = nullptr;
    LONG result = RegOpenKeyExW(
        HKEY_CURRENT_USER,
        kRegistryRunKey,
        0,
        KEY_SET_VALUE,
        &hKey);

    if (result != ERROR_SUCCESS)
        return;

    if (value)
    {
        // Write the path of the current executable.
        wchar_t exePath[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);

        result = RegSetValueExW(
            hKey,
            kAppName,
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(exePath),
            static_cast<DWORD>((wcslen(exePath) + 1) * sizeof(wchar_t)));
    }
    else
    {
        RegDeleteValueW(hKey, kAppName);
    }

    RegCloseKey(hKey);
}

} // namespace BatteryTray
