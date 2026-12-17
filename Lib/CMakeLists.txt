set(CMAKE_FOLDER BlenderSupport)

add_subdirectory(BlenderSupport)

if (EACP_HAS_GPU)
    if (BLENDER_SUPPORT_BUILD_RENDER)
        add_subdirectory(BlenderSupportRender)
    endif ()

    add_subdirectory(BlenderSupportBlocks)
endif ()
