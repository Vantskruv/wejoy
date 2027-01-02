cmake_minimum_required(VERSION 4.0)

project(wejoy LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)

pkg_search_module(LUA REQUIRED IMPORTED_TARGET lua lua-5.5 lua5.5 lua-5.4 lua5.4)
pkg_search_module(LIBEVDEV REQUIRED IMPORTED_TARGET libevdev)
pkg_check_modules(LIBUDEV REQUIRED IMPORTED_TARGET libudev)

add_library(wejoy_core STATIC
    src/suinput.c
    src/hardwaredevice.cpp
    src/virtualdevice.cpp
    src/wejoy.cpp
)

target_include_directories(wejoy_core
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(wejoy_core
  PUBLIC
    PkgConfig::LIBEVDEV
    PkgConfig::LIBUDEV
    PkgConfig::LUA
)

add_executable(wejoy src/main.cpp)
target_link_libraries(wejoy PRIVATE wejoy_core)

install(TARGETS wejoy
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES data/99-wejoy.rules
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/udev/rules.d
)
