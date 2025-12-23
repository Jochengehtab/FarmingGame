cmake_minimum_required(VERSION 3.14) # Slightly higher version needed for FetchContent

project(FarmingGame VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ------------------------------------------------------------------------------
# AUTOMATICALLY DOWNLOAD & BUILD SDL3
# ------------------------------------------------------------------------------
include(FetchContent)

message(STATUS "Fetching SDL3 from GitHub (this may take a while the first time)...")

FetchContent_Declare(
        SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        release-3.2.0  # Uses the stable 3.2.0 release
        GIT_SHALLOW    TRUE           # Downloads faster
        GIT_PROGRESS   TRUE
)

FetchContent_MakeAvailable(SDL3)

# ------------------------------------------------------------------------------
# SOURCE FILES
# ------------------------------------------------------------------------------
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

# ------------------------------------------------------------------------------
# EXECUTABLE
# ------------------------------------------------------------------------------
add_executable(FarmingGame ${SOURCES})

# Include current directory so .cpp can find .h
target_include_directories(FarmingGame PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# ------------------------------------------------------------------------------
# LINKING
# ------------------------------------------------------------------------------
# Link against the target created by FetchContent (SDL3::SDL3)
target_link_libraries(FarmingGame PRIVATE SDL3::SDL3)

# ------------------------------------------------------------------------------
# WINDOWS HELPER (Copies SDL3.dll to the .exe folder)
# ------------------------------------------------------------------------------
if(WIN32)
    add_custom_command(TARGET FarmingGame POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:FarmingGame>
            COMMENT "Copying SDL3.dll to binary directory..."
    )
endif()