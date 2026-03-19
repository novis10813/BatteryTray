cmake_minimum_required(VERSION 3.20)
project(BatteryTray LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── NuGet restore ────────────────────────────────────────────────
find_program(NUGET_EXE nuget PATHS "${CMAKE_SOURCE_DIR}" ENV PATH)
if(NOT NUGET_EXE)
    message(STATUS "nuget.exe not found in PATH – downloading…")
    set(NUGET_EXE "${CMAKE_BINARY_DIR}/nuget.exe")
    if(NOT EXISTS "${NUGET_EXE}")
        file(DOWNLOAD
            "https://dist.nuget.org/win-x86-commandline/latest/nuget.exe"
            "${NUGET_EXE}"
        )
    endif()
endif()

set(PACKAGES_DIR "${CMAKE_SOURCE_DIR}/packages")
if(NOT EXISTS "${PACKAGES_DIR}/Microsoft.Windows.CppWinRT")
    execute_process(
        COMMAND "${NUGET_EXE}" restore "${CMAKE_SOURCE_DIR}/packages.config"
                -OutputDirectory "${PACKAGES_DIR}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    )
endif()

# ── Package root paths ───────────────────────────────────────────
set(CPPWINRT_ROOT   "${PACKAGES_DIR}/Microsoft.Windows.CppWinRT.2.0.240405.15")
set(XAMLAPP_ROOT    "${PACKAGES_DIR}/Microsoft.Toolkit.Win32.UI.XamlApplication.6.1.2")
set(XAMLSDK_ROOT    "${PACKAGES_DIR}/Microsoft.Toolkit.Win32.UI.SDK.6.1.2")
set(WINUI_ROOT      "${PACKAGES_DIR}/Microsoft.UI.Xaml.2.8.7")
set(JSON_ROOT       "${PACKAGES_DIR}/nlohmann.json.3.11.3")

# ── Run cppwinrt.exe to generate projection headers ─────────────
set(CPPWINRT_EXE "${CPPWINRT_ROOT}/bin/cppwinrt.exe")
set(CPPWINRT_OUT "${CMAKE_BINARY_DIR}/cppwinrt")
if(NOT EXISTS "${CPPWINRT_OUT}/winrt/base.h")
    file(MAKE_DIRECTORY "${CPPWINRT_OUT}")
    execute_process(
        COMMAND "${CPPWINRT_EXE}" -input sdk -output "${CPPWINRT_OUT}"
    )
endif()

# ── Sources ──────────────────────────────────────────────────────
set(SOURCES
    src/main.cpp
    src/pch.cpp
    src/Settings.cpp
    src/TrayIcon.cpp
    src/DynamicIcon.cpp
    src/BluetoothMonitor.cpp
    src/DeviceFlyout.cpp
    src/SettingsMenu.cpp
    src/NotificationManager.cpp
)

add_executable(BatteryTray WIN32 ${SOURCES} resources/resource.rc)

target_precompile_headers(BatteryTray PRIVATE src/pch.h)

target_include_directories(BatteryTray PRIVATE
    src
    "${CPPWINRT_OUT}"
    "${JSON_ROOT}/build/native/include"
    "${WINUI_ROOT}/lib/uap10.0"
    "${XAMLAPP_ROOT}/include"
    "${XAMLSDK_ROOT}/include"
)

# Force MSVC to read and emit UTF-8 (avoids CP950/Big5 misinterpretation)
target_compile_options(BatteryTray PRIVATE /utf-8)

target_compile_definitions(BatteryTray PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    WINRT_LEAN_AND_MEAN
    _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS
    UNICODE
    _UNICODE
)

# ── Link libraries ───────────────────────────────────────────────
target_link_libraries(BatteryTray PRIVATE
    windowsapp
    shell32
    setupapi
    bluetoothapis
    gdiplus
    dwmapi
    user32
    advapi32
    shlwapi
    ole32
    runtimeobject
    cfgmgr32
)

# ── Manifest ─────────────────────────────────────────────────────
set_target_properties(BatteryTray PROPERTIES
    LINK_FLAGS "/MANIFEST:EMBED /MANIFESTINPUT:\"${CMAKE_SOURCE_DIR}/resources/app.manifest\""
    VS_DPI_AWARE "PerMonitor"
)
