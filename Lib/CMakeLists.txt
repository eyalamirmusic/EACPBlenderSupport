set(CMAKE_FOLDER BlenderSupport)

add_subdirectory(BlenderSupport)

if (EACP_HAS_GPU)
    add_subdirectory(BlenderSupportRender)
endif ()
