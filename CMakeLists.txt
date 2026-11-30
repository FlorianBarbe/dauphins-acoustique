cmake_minimum_required(VERSION 3.16)
project(dauphins_acoustique LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
find_package(PNG REQUIRED)
find_package(X11 REQUIRED)
find_package(Threads REQUIRED)

add_library(dauphins-core STATIC src/analysis.cpp src/spectrum.cpp src/live_view.cpp src/click_detector.cpp)
target_link_libraries(dauphins-core PUBLIC PNG::PNG X11::X11 Threads::Threads)
target_include_directories(dauphins-core PUBLIC src)
target_compile_options(dauphins-core PRIVATE -Wall -Wextra -Wpedantic $<$<NOT:$<CONFIG:Debug>>:-O2>)

add_executable(dauphins-live src/main.cpp)
target_link_libraries(dauphins-live PRIVATE dauphins-core PkgConfig::ALSA)
target_compile_options(dauphins-live PRIVATE -Wall -Wextra -Wpedantic $<$<NOT:$<CONFIG:Debug>>:-O2>)

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME analyse_signal_8khz
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_pipeline.py $<TARGET_FILE:dauphins-live>)
    add_executable(test-live tests/test_live.cpp)
    target_link_libraries(test-live PRIVATE dauphins-core)
    add_test(NAME spectrogramme_direct COMMAND test-live)
    add_test(NAME detection_impulsions
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_click_detector.py $<TARGET_FILE:dauphins-live>)
endif()
