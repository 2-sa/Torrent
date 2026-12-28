cmake_minimum_required(VERSION 3.20)
project(qBittorrentModernInstaller LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT so qBittorrent-Setup.exe runs with zero external runtime DLL dependencies.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(QBT_DIST_DIR "" CACHE PATH "Directory containing qBittorrent distribution files (qbittorrent.exe, Qt6 DLLs, plugins)")
set(QBT_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../../src/icons/qbittorrent.ico" CACHE FILEPATH "Path to qbittorrent.ico")
set(QBT_INSTALLER_VER_MAJOR 5 CACHE STRING "Major version")
set(QBT_INSTALLER_VER_MINOR 4 CACHE STRING "Minor version")
set(QBT_INSTALLER_VER_PATCH 0 CACHE STRING "Patch version")
set(QBT_INSTALLER_VER_STR "${QBT_INSTALLER_VER_MAJOR}.${QBT_INSTALLER_VER_MINOR}.${QBT_INSTALLER_VER_PATCH}" CACHE STRING "Display version string")

if(NOT QBT_DIST_DIR)
    message(FATAL_ERROR "QBT_DIST_DIR must be set to the folder containing qbittorrent.exe and Qt6 runtime files.")
endif()

cmake_path(ABSOLUTE_PATH QBT_DIST_DIR NORMALIZE OUTPUT_VARIABLE QBT_DIST_DIR_ABS)
cmake_path(ABSOLUTE_PATH QBT_ICON_PATH NORMALIZE OUTPUT_VARIABLE QBT_ICON_PATH_ABS)
file(TO_CMAKE_PATH "${QBT_ICON_PATH_ABS}" QBT_ICON_PATH)

add_executable(PackPayload PackPayload.cpp)
target_link_libraries(PackPayload PRIVATE cabinet)
if(MSVC)
    target_compile_options(PackPayload PRIVATE /W4 /WX /utf-8)
    target_compile_definitions(PackPayload PRIVATE UNICODE _UNICODE)
endif()

set(QBT_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${QBT_GENERATED_DIR}")
set(QBT_PAYLOAD_BIN "${QBT_GENERATED_DIR}/qBittorrentPayload.bin")
file(TO_CMAKE_PATH "${QBT_PAYLOAD_BIN}" QBT_PAYLOAD_BIN)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/Installer.rc.in"
    "${QBT_GENERATED_DIR}/Installer.rc"
    @ONLY
)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/InstallerPayload.rc.in"
    "${QBT_GENERATED_DIR}/InstallerPayload.rc"
    @ONLY
)

add_custom_command(
    OUTPUT "${QBT_PAYLOAD_BIN}"
    COMMAND PackPayload "${QBT_DIST_DIR_ABS}" "${QBT_PAYLOAD_BIN}"
    DEPENDS PackPayload
    COMMENT "Packing qBittorrent distribution directory into LZMS payload"
    VERBATIM
)
add_custom_target(qBittorrentPayload DEPENDS "${QBT_PAYLOAD_BIN}")

add_executable(qBittorrent-Setup WIN32
    InstallerMain.cpp
    InstallEngine.cpp
    "${QBT_GENERATED_DIR}/Installer.rc"
    "${QBT_GENERATED_DIR}/InstallerPayload.rc"
    app.manifest
)
add_dependencies(qBittorrent-Setup qBittorrentPayload)
target_include_directories(qBittorrent-Setup PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(qBittorrent-Setup PRIVATE
    UNICODE
    _UNICODE
    QBT_INSTALLER_VERSION_WSTR=L"${QBT_INSTALLER_VER_STR}"
)
if(MSVC)
    target_compile_options(qBittorrent-Setup PRIVATE /W4 /WX /utf-8 /guard:cf)
    target_link_options(qBittorrent-Setup PRIVATE /GUARD:CF)
endif()
target_link_libraries(qBittorrent-Setup PRIVATE
    user32
    gdi32
    shell32
    ole32
    advapi32
    d2d1
    dwrite
    dwmapi
    windowscodecs
    cabinet
)
