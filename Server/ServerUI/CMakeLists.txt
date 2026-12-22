cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(ServerUI VERSION 1.0 LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

set(CMAKE_AUTOMOC ON)

find_package(QT NAMES Qt6 Qt5 COMPONENTS Widgets Sql Charts REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Widgets Sql Charts REQUIRED)

add_executable(ServerUI
    main.cpp
    mainwindow.cpp
    mainwindow.h
    overviewpage.cpp
    overviewpage.h
    datawindow.cpp
    datawindow.h
    graphwindow.cpp
    graphwindow.h
    dbconfig.h
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Common/Theme.h
)

target_include_directories(ServerUI PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../Common)
target_link_libraries(ServerUI PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Sql
    Qt${QT_VERSION_MAJOR}::Charts
)
if(TARGET monitor_hardening)
    target_link_libraries(ServerUI PRIVATE monitor_hardening)
endif()

# The UI launches the `Server` executable located next to it (both are placed in
# <build>/bin by the top-level CMakeLists). Configuration and TLS keys are
# chosen at runtime and are intentionally NOT copied into the build tree.
