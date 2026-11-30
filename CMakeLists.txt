cmake_minimum_required(VERSION 3.20)
project(TavrynexoDriverUpdater VERSION 1.0.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: produces a single self-contained exe (no VC++ redistributable needed).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(TavrynexoDriverUpdater WIN32
    src/main.cpp
    src/util.cpp
    src/i18n.cpp
    src/settings.cpp
    src/driver_scanner.cpp
    src/wu_source.cpp
    src/catalog_source.cpp
    src/driver_source.cpp
    src/signature.cpp
    src/backup.cpp
    src/scheduler.cpp
    src/engine.cpp
    src/ui.cpp
    src/ui_pages.cpp
    resources/app.rc
    resources/app.manifest
)

target_include_directories(TavrynexoDriverUpdater PRIVATE resources src)
target_compile_definitions(TavrynexoDriverUpdater PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_compile_options(TavrynexoDriverUpdater PRIVATE /utf-8 /W3 /EHsc /MP)
target_link_options(TavrynexoDriverUpdater PRIVATE /MANIFESTUAC:NO)
target_link_libraries(TavrynexoDriverUpdater PRIVATE
    d2d1 dwrite windowscodecs dwmapi setupapi cfgmgr32 newdev ole32 oleaut32 uuid shell32 user32 gdi32 advapi32 shlwapi bcrypt urlmon wininet)
