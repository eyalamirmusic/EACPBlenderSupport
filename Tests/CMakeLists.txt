set(CMAKE_FOLDER Tests)

find_package(NanoTest REQUIRED)

set(NANO_TEST_GROUP_BY PREFIX)

nano_add_executable(BlenderSupportTests
        SOURCES
            Bounds.cpp
            EnvironmentTests.cpp
            GltfImporter.cpp
            ImageDecode.cpp
            LightsAndUvTransform.cpp
            ModelFormatTests.cpp
            OwnAssets.cpp
        TARGETS blender-support)

target_compile_definitions(BlenderSupportTests PRIVATE
        BLENDER_OWN_ASSET_DIRECTORY="${CMAKE_SOURCE_DIR}/Assets")

option(BLENDER_SUPPORT_FETCH_SAMPLE_ASSETS "Test pinned Khronos glTF samples" ON)
if (BLENDER_SUPPORT_FETCH_SAMPLE_ASSETS)
    include(SampleAssets)
endif ()

if (EACP_HAS_GPU)
    nano_add_executable(BlenderSupportRenderTests
            SOURCES
                EnvironmentRenderTests.cpp
                PbrRenderTests.cpp
                RenderTests.cpp
            TARGETS blender-support-render eacp-test-support)

    target_compile_definitions(BlenderSupportRenderTests PRIVATE
            BLENDER_OWN_ASSET_DIRECTORY="${CMAKE_SOURCE_DIR}/Assets")
endif ()

if (EMSCRIPTEN)
    target_link_options(BlenderSupportTests PRIVATE -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1)
endif ()
