cmake_minimum_required(VERSION 3.31)

if (CMAKE_SYSTEM_NAME STREQUAL "Android" AND NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/CMake/AndroidToolchain.cmake")
endif ()

project(EACPBlenderSupport VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if (APPLE)
    enable_language(OBJCXX)
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_LINK_OBJC_RUNTIME NO)
endif ()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/CMake")

include(CPM)

find_package(eacp REQUIRED)

# eacp runs this for itself only when it is the top-level project: the Apple
# deployment target and the libc++ transitive-include flag.
if (PROJECT_IS_TOP_LEVEL)
    eacp_default_setup()
endif ()

# Off for a game that draws through blender-support-blocks or a renderer of its
# own: the PBR renderer, its demos and its suite are then not built.
option(BLENDER_SUPPORT_BUILD_RENDER
        "Build blender-support-render, the PBR renderer" ON)

add_subdirectory(Lib)

option(BLENDER_SUPPORT_ENABLE_EXAMPLES "Build the EACPBlenderSupport demo apps"
        ${PROJECT_IS_TOP_LEVEL})
option(BLENDER_SUPPORT_ENABLE_TESTS "Build the EACPBlenderSupport tests"
        ${PROJECT_IS_TOP_LEVEL})

# The demos draw through eacp's GPU module, which eacp builds only where it has
# a GPU backend: EACP_HAS_GPU, published to the cache once eacp is added.
if (BLENDER_SUPPORT_ENABLE_EXAMPLES AND EACP_HAS_GPU)
    add_subdirectory(Apps)
endif ()

if (BLENDER_SUPPORT_ENABLE_TESTS)
    enable_testing()
    add_subdirectory(Tests)
endif ()
