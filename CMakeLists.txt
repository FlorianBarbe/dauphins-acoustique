cmake_minimum_required(VERSION 3.16)
project(dauphins_acoustique LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)

add_executable(dauphins-live src/main.cpp)
target_link_libraries(dauphins-live PRIVATE PkgConfig::ALSA)
