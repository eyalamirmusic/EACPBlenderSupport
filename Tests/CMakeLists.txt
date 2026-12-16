set(CMAKE_FOLDER Tests)

find_package(NanoTest REQUIRED)

set(NANO_TEST_GROUP_BY PREFIX)

nano_add_executable(BlenderSupportTests
        SOURCES
            Bounds.cpp
            GltfImporter.cpp
            ImageDecode.cpp
            ModelFormatTests.cpp
        TARGETS blender-support)

option(BLENDER_SUPPORT_FETCH_SAMPLE_ASSETS "Test pinned Khronos glTF samples" ON)
if (BLENDER_SUPPORT_FETCH_SAMPLE_ASSETS)
    include(SampleAssets)
endif ()

if (EMSCRIPTEN)
    target_link_options(BlenderSupportTests PRIVATE -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1)
endif ()
