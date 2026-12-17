set(CMAKE_FOLDER BlenderSupport)

add_subdirectory(BlenderSupport)

if (EACP_HAS_GPU)
    # The renderer links the blocks, so they come first.
    add_subdirectory(BlenderSupportBlocks)

    if (BLENDER_SUPPORT_BUILD_RENDER)
        add_subdirectory(BlenderSupportRender)
    endif ()
endif ()
