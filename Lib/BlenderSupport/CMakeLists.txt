add_library(blender-support STATIC)

target_sources(blender-support PRIVATE
        ModelFormat.cpp)

# The include root is Lib/, so code spells its includes
# <BlenderSupport/BlenderSupport.h>, the same shape as eacp's <eacp/GPU/GPU.h>.
target_include_directories(blender-support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

target_link_libraries(blender-support PUBLIC eacp-core)

set_default_target_setting(blender-support)
add_ide_sources(blender-support)
