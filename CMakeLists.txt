cmake_minimum_required(VERSION 3.28)
project(medieval_game VERSION 0.4.0 LANGUAGES C CXX)

# Keep all built executables and shared libraries in build/<Config>/
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

option(BGL_BUILD_TESTING "Build unit test suites" ON)
if(BGL_BUILD_TESTING AND NOT EMSCRIPTEN)
    enable_testing()
endif()

# 1. Core bgl-Engine (C++23 RHI, GPU, Scene, UI, Audio, Public SDK & Tools)
add_subdirectory(engine)

# 2. Games (Simulation + Native/WASM Applications)
add_subdirectory(games/medieval)

option(BUILD_RACER "Build 3D Arcade Racer prototype" ON)
if(BUILD_RACER)
    add_subdirectory(games/3d-racer)
endif()
