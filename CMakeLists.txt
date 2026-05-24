cmake_minimum_required(VERSION 3.24)

project(FarmingGame VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF) # Enforces strict standard C++

# Check if the compiler supports Interprocedural Optimization (LTO)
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

# Force Static Library on iOS/macOS/Windows, and Shared on Linux/Android
if(APPLE OR WIN32)
    # Desktop Windows & macOS/iOS: Build Statically to avoid dynamic linking issues
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build shared libraries" FORCE)
    set(SDL_SHARED         OFF CACHE BOOL "Build Shared Library" FORCE)
    set(SDL_STATIC         ON  CACHE BOOL "Build Static Library" FORCE)
else()
    # Linux & Android: Build Shared (Android requires .so files)
    set(BUILD_SHARED_LIBS ON  CACHE BOOL "Build shared libraries" FORCE)
    set(SDL_SHARED         ON  CACHE BOOL "Build Shared Library" FORCE)
    set(SDL_STATIC         OFF CACHE BOOL "Build Static Library" FORCE)
endif()

# Download and build SDL3
include(FetchContent)

message(STATUS "Fetching SDL3...")

FetchContent_Declare(
        SDL3
        URL      https://github.com/libsdl-org/SDL/releases/download/release-3.4.4/SDL3-3.4.4.zip
        FIND_PACKAGE_ARGS
)

FetchContent_MakeAvailable(SDL3)

message(STATUS "Fetching SDL3_image...")

FetchContent_Declare(
        SDL3_image
        URL      https://github.com/libsdl-org/SDL_image/releases/download/release-3.4.2/SDL3_image-3.4.2.zip
)

# Disable vendoring so SDL_image uses its built-in, header-only STB image backend
set(SDLIMAGE_VENDORED OFF CACHE BOOL "Use vendored third-party libraries" FORCE)

FetchContent_MakeAvailable(SDL3_image)

# Source Files
set(SOURCES
        src/main.cpp

        # Engine
        src/engine/input/mouse.h
        src/engine/ui/button.h
        src/engine/ui/text.h
        src/engine/utils/helper.h
        src/engine/utils/PerlinNoise.hpp

        # Game
        src/game/core/consts.h
        src/game/model/entities/player.h
        src/game/model/entities/country.h
        src/game/model/map_model.h
        src/game/view/map_renderer.h
        src/game/model/world_model.h
        src/game/view/world_renderer.h
        src/game/core/types.h
        src/engine/view/camera.h
        src/engine/ui/ui_manager.h
        src/engine/view/idle_animation.h
        src/engine/input/keyboard.h
        src/game/view/forest.h
        src/game/model/tile_model.h
        src/game/view/tile_renderer.h
        src/game/controller/scene.h
        src/game/controller/scene_manager.h
        src/game/controller/world_scene.h
        src/game/controller/application.cpp
        src/game/controller/application.h
        src/game/model/entities/player.cpp
        src/game/controller/world_scene.cpp
        src/game/controller/tile_scene.h
        src/game/controller/tile_scene.cpp
        src/engine/input/virtual_joystick.h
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

# Compiler settings
target_include_directories(FarmingGame PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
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

# Link Static on iOS and Windows
if(APPLE OR WIN32)
    target_link_libraries(FarmingGame PRIVATE SDL3::SDL3-static)
else()
    # Link Shared on Linux/Android/macOS
    target_link_libraries(FarmingGame PRIVATE SDL3::SDL3)
endif()

target_link_libraries(FarmingGame PRIVATE SDL3_image::SDL3_image)