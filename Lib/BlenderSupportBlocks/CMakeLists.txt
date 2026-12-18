add_library(blender-support-blocks STATIC)

target_sources(blender-support-blocks PRIVATE
        Bloom/Bloom.cpp
        Bloom/BloomChain.cpp
        Bloom/BloomComposite.cpp
        Bloom/BloomPrograms.cpp
        Culling/Frustum.cpp
        Instances/InstanceLists.cpp
        Instances/InstanceStreams.cpp
        Mesh/GpuMesh.cpp
        Mesh/MeshVertices.cpp
        Quality/QualityGovernor.cpp
        Shading/Shading.cpp
        Shadows/CascadedShadowMap.cpp
        Shadows/CascadedShadowReceiver.cpp
        Shadows/LocalShadowReceivers.cpp
        Shadows/PointShadowMap.cpp
        Shadows/ShadowFitting.cpp
        Shadows/ShadowMap.cpp
        Shadows/ShadowReceiver.cpp
        Shadows/ShadowTargets.cpp
        Shadows/SpotShadowMaps.cpp
        Sky/GradientSkyProgram.cpp)

target_include_directories(blender-support-blocks PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

# The blocks stand apart from blender-support-render: a game links these and
# its own shaders without the PBR renderer.
target_link_libraries(blender-support-blocks PUBLIC blender-support eacp-gpu)

set_default_target_setting(blender-support-blocks)
add_ide_sources(blender-support-blocks)
eacp_enable_unity_build(blender-support-blocks)

# The shader tool cannot link this library, whose embedded blobs are its
# output, so it builds the shader-authoring sources (EDSL only, nothing that
# needs more than eacp-gpu and blender-support) itself.
eacp_add_precompiled_shaders(blender-support-blocks
        SOURCES
            Shaders/BlocksShaderSet.cpp
            Bloom/BloomComposite.cpp
            Bloom/BloomPrograms.cpp
            Shading/Shading.cpp
            Shadows/CascadedShadowReceiver.cpp
            Shadows/LocalShadowReceivers.cpp
            Shadows/ShadowReceiver.cpp
            Sky/GradientSkyProgram.cpp
        LINK blender-support)

if (TARGET blender-support-blocks-shaders)
    target_include_directories(blender-support-blocks-shaders PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/..")
endif ()
