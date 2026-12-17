# A project of its own for RunExportProjectTest.cmake: exports
# ASSET_SOURCES in SOURCE_DIRECTORY to COMMITTED_DIRECTORY through
# blender_export_assets with ASSET_OPTIONS, and writes the .glb files the build uses to
# exported-assets.txt.
cmake_minimum_required(VERSION 3.31)
project(BlenderExportProject LANGUAGES NONE)

include("${BLENDER_SUPPORT_ROOT}/CMake/BlenderExport.cmake")

add_custom_target(Assets ALL)

blender_export_assets(Assets
        DIRECTORY "${SOURCE_DIRECTORY}"
        SOURCES ${ASSET_SOURCES}
        OUTPUT_DIR "${COMMITTED_DIRECTORY}"
        OPTIONS ${ASSET_OPTIONS}
        OUTPUT_VARIABLE exported_assets)

file(WRITE "${CMAKE_BINARY_DIR}/exported-assets.txt" "${exported_assets}")
