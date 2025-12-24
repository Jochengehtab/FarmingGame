cmake_minimum_required(VERSION 3.22)

project(FarmingGame VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF) # Enforces strict standard C++

# Check if the compiler supports Interprocedural Optimization (LTO)
# This makes the final game run faster by optimizing across files.
include(CheckIPOSupported)
check_ipo_supported(RESULT result OUTPUT output)
if(result)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()

# We disable parts of SDL3 we don't need to speed up the initial build.
set(SDL_TEST_LIBRARY    OFF CACHE BOOL "Disable SDL test library" FORCE)
set(SDL_TESTS           OFF CACHE BOOL "Disable SDL tests" FORCE)
set(SDL_HAPTIC          OFF CACHE BOOL "Disable SDL haptic subsystem" FORCE)
set(SDL_SENSOR          OFF CACHE BOOL "Disable SDL sensor subsystem" FORCE)

# Force Static Library on iOS to avoid signing headaches
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(SDL_SHARED OFF CACHE BOOL "Build Shared Library" FORCE)
    set(SDL_STATIC ON  CACHE BOOL "Build Static Library" FORCE)
endif()

# Download and build SDL3
include(FetchContent)

message(STATUS "Fetching SDL3 (Optimized config)...")

FetchContent_Declare(
        SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        release-3.2.28
        GIT_SHALLOW    TRUE
        GIT_PROGRESS   TRUE
)

FetchContent_MakeAvailable(SDL3)

# Source Files
set(SOURCES
        main.cpp
        consts.h
        country.h
        helper.h
        map.h
        mouse.h
        PerlinNoise.hpp
        player.h
        text.h
        world.h
        button.h
)


if(ANDROID)
    # Android needs a Shared Library
    add_library(FarmingGame SHARED ${SOURCES})

    set_target_properties(FarmingGame PROPERTIES OUTPUT_NAME "main")

    target_compile_definitions(FarmingGame PRIVATE GL_GLEXT_PROTOTYPES)
else()
    # Desktop needs an Executable
    # WIN32: Hides the console window on Windows
    # MACOSX_BUNDLE: Creates a FarmingGame.app folder on macOS
    add_executable(FarmingGame WIN32 MACOSX_BUNDLE ${SOURCES})
endif()

target_include_directories(FarmingGame PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

set_target_properties(FarmingGame PROPERTIES UNITY_BUILD ON)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set_target_properties(FarmingGame PROPERTIES
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.farminggame.test"
            MACOSX_BUNDLE_BUNDLE_NAME "FarmingGame"
            XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
            XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
            XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
    )
endif()

if(MSVC)
    target_compile_options(FarmingGame PRIVATE /W4 /permissive- /MP)
else()
    # Basic optimizations for everyone (Linux/Android)
    target_compile_options(FarmingGame PRIVATE -Wall -Wextra -O3)

    # "native" optimization ONLY for Desktop Linux (NOT Android)
    if(NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        target_compile_options(FarmingGame PRIVATE -march=native)
    endif()
endif()

# Linking
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Link static on iOS
    target_link_libraries(FarmingGame PRIVATE SDL3::SDL3-static)
else()
    # Link shared/default on everything else
    target_link_libraries(FarmingGame PRIVATE SDL3::SDL3)
endif()

# Post build
if (WIN32)
    add_custom_command(TARGET FarmingGame POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:FarmingGame>
            COMMENT "Copying SDL3.dll to binary directory..."
    )
endif()