cmake_minimum_required(VERSION 4.0)

project(wejoy LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(PkgConfig REQUIRED)
find_package(Lua REQUIRED)
#find_package(Lua 5.4 REQUIRED)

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
  PRIVATE
    ${LUA_INCLUDE_DIR}
)

target_link_libraries(wejoy_core
  PUBLIC
    PkgConfig::LIBEVDEV
    PkgConfig::LIBUDEV
    ${LUA_LIBRARIES}
)

add_executable(wejoy src/main.cpp)
target_link_libraries(wejoy PRIVATE wejoy_core)

install(TARGETS wejoy wejoy_core
  RUNTIME DESTINATION bin
  ARCHIVE DESTINATION lib
)
