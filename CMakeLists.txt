cmake_minimum_required(VERSION 3.16)

project(MonitoringSystem VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(MONITOR_BUILD_SERVER "Build the monitoring server" ON)
option(MONITOR_BUILD_CLIENT "Build the monitoring client" ON)
option(MONITOR_BUILD_UI     "Build the Qt desktop UIs"   ON)

# Put every executable in one folder so the UIs can find Server/Client next to them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Security hardening applied to every target.
add_library(monitor_hardening INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(monitor_hardening INTERFACE
        -Wall -Wextra -Wformat=2 -Wformat-security
        -fstack-protector-strong
        $<$<NOT:$<CONFIG:Debug>>:-D_FORTIFY_SOURCE=2>)
    target_link_options(monitor_hardening INTERFACE -pie -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack)
endif()

if(MONITOR_BUILD_SERVER OR MONITOR_BUILD_CLIENT)
    find_package(Boost 1.75 REQUIRED)
    find_package(OpenSSL REQUIRED)
    find_package(Threads REQUIRED)
    find_package(nlohmann_json 3.2 REQUIRED)
endif()

if(MONITOR_BUILD_SERVER)
    add_subdirectory(Server)
endif()
if(MONITOR_BUILD_CLIENT)
    add_subdirectory(Client)
endif()
if(MONITOR_BUILD_UI)
    if(MONITOR_BUILD_SERVER)
        add_subdirectory(Server/ServerUI)
    endif()
    if(MONITOR_BUILD_CLIENT)
        add_subdirectory(Client/ClientUI)
    endif()
endif()

# Dependencies (Ubuntu 22.04+):
#   sudo apt-get install build-essential cmake libboost-dev libssl-dev nlohmann-json3-dev \
#        libmysqlcppconn-dev qtbase5-dev libqt5charts5-dev libqt5sql5-mysql
