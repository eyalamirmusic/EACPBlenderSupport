set(CMAKE_FOLDER Tests)

find_package(NanoTest REQUIRED)

set(NANO_TEST_GROUP_BY PREFIX)

nano_add_executable(BlenderSupportTests
        SOURCES
            Bounds.cpp
            ImageDecode.cpp
            ModelFormatTests.cpp
        TARGETS blender-support)
