cmake_minimum_required(VERSION 3.25)
project(aember-clock VERSION 0.1.2 LANGUAGES CXX)

# Cross builds with the aember-resources SDK (a minimal Qt 6: Core, Gui,
# Network, the linuxfb/offscreen platforms and the evdev input handlers).
# `aember-cli/run.py build -a <arch>` passes the SDK's OEToolchainConfig.cmake.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTS "Build the unit tests (x64 SDK)" OFF)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network)

add_compile_options(-Wall -Wextra -Wpedantic -Werror)

find_package(Threads REQUIRED)
# Bluetooth: libdbus to bluetoothd (AFL-2.1 OR GPL-2.0-or-later: used under
# the AFL).
find_package(PkgConfig REQUIRED)
pkg_check_modules(DBUS REQUIRED IMPORTED_TARGET dbus-1)

add_library(aember-clock-lib STATIC src/weather.cpp src/settings.cpp
                                    src/backlight.cpp src/alarm-sound.cpp
                                    src/alarm.cpp src/ui.cpp
                                    src/clock-model.cpp src/clock-window.cpp
                                    src/platform.cpp src/wifi.cpp src/fleet.cpp
                                    src/bluetooth.cpp)
target_include_directories(aember-clock-lib PUBLIC include)
# The version the Fleet screen shows; $AEMBER_CLOCK_VERSION overrides it
# (tools/fleet-demo.sh push: a visibly newer release).
set(AEMBER_CLOCK_VERSION "${PROJECT_VERSION}")
if(DEFINED ENV{AEMBER_CLOCK_VERSION})
  set(AEMBER_CLOCK_VERSION "$ENV{AEMBER_CLOCK_VERSION}")
endif()
target_compile_definitions(aember-clock-lib
                           PRIVATE AEMBER_CLOCK_VERSION="${AEMBER_CLOCK_VERSION}")
target_link_libraries(aember-clock-lib PUBLIC Qt6::Core Qt6::Gui Qt6::Network
                                             Threads::Threads PkgConfig::DBUS)

add_executable(aember-clock src/main.cpp)
target_link_libraries(aember-clock PRIVATE aember-clock-lib)
if(CMAKE_BUILD_TYPE STREQUAL "Release")
  target_link_options(aember-clock PRIVATE -s)
endif()

install(TARGETS aember-clock RUNTIME DESTINATION usr/bin)
install(FILES assets/fonts/DejaVuSans.ttf assets/fonts/LICENSE-DejaVu.txt
        DESTINATION usr/share/aember-clock/fonts)

# Qt loads its platform plugin with dlopen, so no NEEDED entry pulls it in:
# install the two the app uses next to Qt's default plugin path
# (/usr/lib/plugins in the SDK's Qt). aember-build-helper then adds their
# libraries from the sysroot. (linuxfb has the evdev handlers built in.)
foreach(plugin Qt6::QLinuxFbIntegrationPlugin Qt6::QOffscreenIntegrationPlugin)
  if(NOT TARGET ${plugin})
    message(FATAL_ERROR "${plugin} missing in the SDK's Qt")
  endif()
  install(IMPORTED_RUNTIME_ARTIFACTS ${plugin}
          LIBRARY DESTINATION usr/lib/plugins/platforms)
endforeach()
# HTTPS for the weather when the SDK's Qt has OpenSSL (aember-resources
# v0.1.18): its TLS plugin; libssl and the CA bundle come from the manifest.
if(TARGET Qt6::QTlsBackendOpenSSLPlugin)
  install(IMPORTED_RUNTIME_ARTIFACTS Qt6::QTlsBackendOpenSSLPlugin
          LIBRARY DESTINATION usr/lib/plugins/tls)
endif()

if(BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
