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
        FIND_PACKAGE_ARGS 3.4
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
        src/game/model/world_model.h
        src/game/view/world_renderer.h
        src/game/core/types.h
        src/engine/view/camera.h
        src/engine/ui/ui_manager.h
        src/engine/view/character_animation.h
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
        src/game/controller/strategy_scene.cpp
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

# --- Assets Packaging Pipeline ---

# Define the source assets directory
set(ASSETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets")

if(APPLE)
    # macOS/iOS: Gather all files and register them as Apple Bundle resources.
    # This automatically packages them inside FarmingGame.app/Contents/Resources/
    file(GLOB_RECURSE APPLE_RESOURCES "${ASSETS_DIR}/*")

    # Associate resources with the binary
    target_sources(FarmingGame PRIVATE ${APPLE_RESOURCES})

    set_target_properties(FarmingGame PROPERTIES
            RESOURCE "${APPLE_RESOURCES}"
            MACOSX_BUNDLE TRUE
    )

    # Ensure folder structure is preserved inside the Resources bundle
    foreach(resource_file ${APPLE_RESOURCES})
        file(RELATIVE_PATH relative_path "${ASSETS_DIR}" "${resource_file}")
        get_filename_component(relative_dir "${relative_path}" DIRECTORY)
        set_source_files_properties("${resource_file}" PROPERTIES
                MACOSX_PACKAGE_LOCATION "Resources/assets/${relative_dir}"
        )
    endforeach()

elseif(WIN32 OR LINUX)
    # Refresh artwork even when a build only changes PNGs and does not relink.
    add_custom_target(FarmingGameAssets ALL
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${ASSETS_DIR}"
            "$<TARGET_FILE_DIR:FarmingGame>/assets"
            COMMENT "Deploying assets to build output directory..."
    )
    add_dependencies(FarmingGame FarmingGameAssets)
endif()

# The animation and multitouch checks run with SDL's headless software renderer.
include(CTest)
if(BUILD_TESTING AND NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_executable(character_animation_tests
            tests/character_animation_tests.cpp
            tests/world_movement_tests.cpp
            tests/terrain_height_tests.cpp
            src/game/model/entities/player.cpp
    )
    target_include_directories(character_animation_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(character_animation_tests PRIVATE SDL3::SDL3 SDL3_image::SDL3_image)
    add_custom_command(TARGET character_animation_tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${ASSETS_DIR}" "$<TARGET_FILE_DIR:character_animation_tests>/assets"
    )
    add_test(NAME character_animation COMMAND character_animation_tests)
    add_executable(scene_transition_tests
            tests/scene_transition_tests.cpp
            src/game/controller/world_scene.cpp
            src/game/controller/tile_scene.cpp
            src/game/model/entities/player.cpp
    )
    target_include_directories(scene_transition_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(scene_transition_tests PRIVATE SDL3::SDL3 SDL3_image::SDL3_image)
    add_custom_command(TARGET scene_transition_tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${ASSETS_DIR}" "$<TARGET_FILE_DIR:scene_transition_tests>/assets"
    )
    add_test(NAME scene_transition COMMAND scene_transition_tests)

    add_executable(world_water_tests tests/world_water_tests.cpp)
    target_include_directories(world_water_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(world_water_tests PRIVATE SDL3::SDL3 SDL3_image::SDL3_image)
    add_test(NAME world_water COMMAND world_water_tests)

    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME character_pixel_source
                COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/draw_character_sprites.py" --check)
    endif()
endif()
