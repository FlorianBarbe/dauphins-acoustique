cmake_minimum_required(VERSION 3.16)
project(dauphins_acoustique LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
find_package(PNG REQUIRED)
find_package(Threads REQUIRED)

add_executable(dauphins-live src/main.cpp src/analysis.cpp)
target_link_libraries(dauphins-live PRIVATE PkgConfig::ALSA PNG::PNG Threads::Threads)
target_compile_options(dauphins-live PRIVATE -Wall -Wextra -Wpedantic)

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME analyse_signal_8khz
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_pipeline.py $<TARGET_FILE:dauphins-live>)
endif()
