cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

if ("${CMAKE_SYSTEM_NAME}" STREQUAL "iOS" OR IOS)
    set(CMAKE_OSX_ARCHITECTURES "arm64")
else()
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
endif()

project(Subbot1 VERSION 0.1.0)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    src/*.cpp
)

add_library(${PROJECT_NAME} SHARED ${SOURCES})

# Compile and link the portable xyzBot 1.17 core modules used by the CBF
# macro bridge. The original Engine/Loop hooks are retained under vendor/
# as source reference, but intentionally not linked: Subbot1 already owns
# the GD timing hooks and layering a second getModifiedDelta/processCommands
# engine would create two competing physics loops.
target_sources(${PROJECT_NAME} PRIVATE
    vendor/xyzbot-1.17.0/src/core/State.cpp
    vendor/xyzbot-1.17.0/src/core/Format.cpp
    vendor/xyzbot-1.17.0/src/core/Import.cpp
    vendor/xyzbot-1.17.0/src/core/Backstep.cpp
)
target_include_directories(${PROJECT_NAME} PRIVATE
    vendor/xyzbot-1.17.0/src
    vendor/xyzbot-1.17.0/src/core
)
target_include_directories(${PROJECT_NAME} PRIVATE include)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK. Set GEODE_SDK to the Geode SDK directory.")
endif()

message(STATUS "Using Geode SDK: $ENV{GEODE_SDK}")
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

# ImGui renderer/input bridge for Cocos + Geode. Keep the backend pinned so
# its Android touch and GLES2 paths do not drift underneath this mod.
set(IMGUI_VERSION "v1.92.4" CACHE STRING "" FORCE)
set(IMGUI_HOOK_EARLY OFF CACHE BOOL "" FORCE)
set(IMGUI_ILL_HANDLE_TOUCHES OFF CACHE BOOL "" FORCE)
CPMAddPackage(
    NAME gd-imgui-cocos
    GITHUB_REPOSITORY matcool/gd-imgui-cocos
    GIT_TAG 934958c68b1f050a8976d893584fa71368c1df1f
    PATCHES
        "${CMAKE_CURRENT_SOURCE_DIR}/patches/imgui-cocos-frame-scale-g6.patch"
        "${CMAKE_CURRENT_SOURCE_DIR}/patches/imgui-cocos-phone-touch-g6.patch"
)
target_link_libraries(${PROJECT_NAME} imgui-cocos)

setup_geode_mod(${PROJECT_NAME})
