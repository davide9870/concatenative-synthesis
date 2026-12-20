cmake_minimum_required(VERSION 3.22)

project(ConcatenativeSynthesis VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(APPLE)
    # Apple Silicon nativo; per un binario universale passare -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64".
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "" FORCE)
    endif()
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

option(CS_BUILD_TESTS "Build unit tests" ON)
option(CS_BUILD_CLI "Build the cs-cli tool" ON)
if(APPLE)
    option(CS_COPY_PLUGIN_AFTER_BUILD "Copy the VST3 to ~/Library/Audio/Plug-Ins/VST3 after build" ON)
else()
    option(CS_COPY_PLUGIN_AFTER_BUILD "Copy the VST3 to the user plug-in folder after build" OFF)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# JUCE (versione fissata). Per usare una copia locale: -DFETCHCONTENT_SOURCE_DIR_JUCE=/percorso/JUCE
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.18-security
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

add_subdirectory(core)
add_subdirectory(plugin)

if(CS_BUILD_CLI)
    add_subdirectory(cli)
endif()

if(CS_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.16.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    enable_testing()
    add_subdirectory(tests)
endif()
