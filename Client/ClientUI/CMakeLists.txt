cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(ClientUI VERSION 1.0 LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

set(CMAKE_AUTOMOC ON)

find_package(QT NAMES Qt6 Qt5 COMPONENTS Widgets REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Widgets REQUIRED)

add_executable(ClientUI
    main.cpp
    mainwindow.cpp
    mainwindow.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Common/Theme.h
)

target_include_directories(ClientUI PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../Common)
target_link_libraries(ClientUI PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)
if(TARGET monitor_hardening)
    target_link_libraries(ClientUI PRIVATE monitor_hardening)
endif()

# The UI launches the `Client` executable located next to it (both are placed in
# <build>/bin by the top-level CMakeLists). Configuration and certificates are
# chosen at runtime and are intentionally NOT copied into the build tree.
