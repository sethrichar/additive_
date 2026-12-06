cmake_minimum_required(VERSION 3.22)

# ---------------------------------------------------------------------------
# additive_ — polyphonic waveshaping synthesizer
# DSP core (src/dsp, src/analysis, modules/console) is plain C++20, no JUCE.
# JUCE 8 wraps it (src/plugin, src/ui) and powers tools/render.
# ---------------------------------------------------------------------------

option(ADDITIVE_UNIVERSAL "Build macOS universal binary (arm64;x86_64)" ON)
option(ADDITIVE_BUILD_PLUGIN "Build the JUCE plugin targets" ON)
option(ADDITIVE_BUILD_TOOLS "Build tools/render" ON)
option(ADDITIVE_BUILD_TESTS "Build Catch2 tests" ON)

if(APPLE AND ADDITIVE_UNIVERSAL)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

project(additive_ VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(FetchContent)

# ---- Pinned dependencies ---------------------------------------------------
set(ADDITIVE_JUCE_TAG   "8.0.17-security" CACHE STRING "JUCE git tag")
set(ADDITIVE_CATCH2_TAG "v3.16.1"         CACHE STRING "Catch2 git tag")

if(ADDITIVE_BUILD_TESTS)
  FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        ${ADDITIVE_CATCH2_TAG}
    GIT_SHALLOW    TRUE)
  FetchContent_MakeAvailable(Catch2)
  list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
  include(CTest)
  include(Catch)
endif()

# ---- Pure C++ libraries (no JUCE) -----------------------------------------
add_subdirectory(src/dsp)
add_subdirectory(src/analysis)
add_subdirectory(modules/console)

# ---- JUCE plugin + tools ---------------------------------------------------
if(ADDITIVE_BUILD_PLUGIN OR ADDITIVE_BUILD_TOOLS)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        ${ADDITIVE_JUCE_TAG}
    GIT_SHALLOW    TRUE)
  FetchContent_MakeAvailable(JUCE)
  add_subdirectory(src/plugin)
endif()

if(ADDITIVE_BUILD_TOOLS)
  add_subdirectory(tools/render)
  add_subdirectory(tools/uishot)
  add_subdirectory(tools/presetlevel)
endif()
add_subdirectory(tools/bench)

if(ADDITIVE_BUILD_TESTS)
  add_subdirectory(tests)
endif()
