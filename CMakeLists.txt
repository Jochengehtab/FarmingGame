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

# Download and build SDL3
include(FetchContent)

message(STATUS "Fetching SDL3 (Optimized config)...")

FetchContent_Declare(
        SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        release-3.2.0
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

    # SDL3 requires a specific main function rename on Android
    target_compile_definitions(FarmingGame PRIVATE GL_GLEXT_PROTOTYPES)
else()
    # Desktop needs an Executable
    add_executable(FarmingGame ${SOURCES})
endif()

target_include_directories(FarmingGame PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Enable "Unity Build" (Jumbo Build).
# This merges cpp files into one unit, drastically reducing compile time.
set_target_properties(FarmingGame PROPERTIES UNITY_BUILD ON)



# Add compiler-specific warnings and optimizations
if(MSVC)
    # Windows/Visual Studio Flags
    target_compile_options(FarmingGame PRIVATE
            /W4             # High warning level
            /permissive-    # Enforce standards
            /MP             # Multi-processor compilation
    )
else()
    # Linux/GCC/Clang Flags
    target_compile_options(FarmingGame PRIVATE
            -Wall -Wextra   # Standard warnings
            -O3             # Max optimization (only applies in Release mode)
            -march=native   # Optimize instructions for YOUR specific CPU (Remove if distributing binary to others)
    )
endif()

# Linking
target_link_libraries(FarmingGame PRIVATE SDL3::SDL3)

# Windows Helper
if (WIN32)
    add_custom_command(TARGET FarmingGame POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:FarmingGame>
            COMMENT "Copying SDL3.dll to binary directory..."
    )
endif()