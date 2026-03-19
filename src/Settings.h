#pragma once

#include <string>

namespace BatteryTray {

class Settings
{
public:
    static Settings& Instance();

    void Load();
    void Save();

    int  GetThreshold() const noexcept { return m_threshold; }
    void SetThreshold(int value);

    int  GetIntervalMinutes() const noexcept { return m_intervalMinutes; }
    void SetIntervalMinutes(int value);

    bool GetAutoStart() const noexcept { return m_autoStart; }
    void SetAutoStart(bool value);

private:
    Settings() = default;
    Settings(const Settings&) = delete;
    Settings& operator=(const Settings&) = delete;

    std::wstring GetSettingsPath() const;

    int  m_threshold       = 20;
    int  m_intervalMinutes = 5;
    bool m_autoStart       = false;

    static constexpr int ThresholdMin = 5;
    static constexpr int ThresholdMax = 50;
    static constexpr int IntervalMin  = 1;
    static constexpr int IntervalMax  = 30;
};

} // namespace BatteryTray
