# A project of its own for RunExportProjectTest.cmake: exports
# ASSET_SOURCES in SOURCE_DIRECTORY to COMMITTED_DIRECTORY through
# blender_export_assets with ASSET_OPTIONS, and writes the .glb files the build uses to
# exported-assets.txt. FRESHNESS_TESTS registers the freshness tests: `keyword`
# through the export call's FRESHNESS_TEST, `separate` through
# blender_add_export_freshness_tests in Tests/, apart from the export.
cmake_minimum_required(VERSION 3.31)
project(BlenderExportProject LANGUAGES NONE)

include("${BLENDER_SUPPORT_ROOT}/CMake/BlenderExport.cmake")

if (FRESHNESS_TESTS)
    enable_testing()
endif ()

add_custom_target(Assets ALL)

set(freshness_keyword "")

if (FRESHNESS_TESTS STREQUAL "keyword")
    set(freshness_keyword FRESHNESS_TEST)
endif ()

blender_export_assets(Assets
        DIRECTORY "${SOURCE_DIRECTORY}"
        SOURCES ${ASSET_SOURCES}
        OUTPUT_DIR "${COMMITTED_DIRECTORY}"
        OPTIONS ${ASSET_OPTIONS}
        OUTPUT_VARIABLE exported_assets
        ${freshness_keyword})

file(WRITE "${CMAKE_BINARY_DIR}/exported-assets.txt" "${exported_assets}")

if (FRESHNESS_TESTS STREQUAL "separate")
    add_subdirectory(Tests)
endif ()
