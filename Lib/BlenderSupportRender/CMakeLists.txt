add_library(blender-support-render STATIC)

target_sources(blender-support-render PRIVATE
        AnimatedModel.cpp
        Analysis/ImageAnalysis.cpp
        Analysis/ImageComparison.cpp
        Deformation.cpp
        Environment/EnvironmentLighting.cpp
        Environment/SkyRenderer.cpp
        FlyThroughCamera.cpp
        GpuModel.cpp
        Input/OrbitControls.cpp
        Input/TouchNavigation.cpp
        MaterialMaps.cpp
        ModelImageView.cpp
        OrbitCamera.cpp
        PbrBinding.cpp
        PoseDeformation.cpp
        Renderer.cpp
        Shadows/ShadowRenderer.cpp
        SkeletonOverlay.cpp
        Tonemap.cpp
        Transmission/SceneColour.cpp)

target_include_directories(blender-support-render PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

# The renderer's instance transforms and tone curves are the blocks'.
target_link_libraries(blender-support-render PUBLIC
        blender-support blender-support-blocks eacp-gpu)

set_default_target_setting(blender-support-render)
add_ide_sources(blender-support-render)
eacp_enable_unity_build(blender-support-render)

# The shader tool reads the headers but cannot link this library, whose
# embedded blobs are the tool's output; it links the blocks, whose shading
# functions the renderer's shaders call.
eacp_add_precompiled_shaders(blender-support-render
        SOURCES Shaders/ShaderSet.cpp
        LINK blender-support blender-support-blocks)

if (TARGET blender-support-render-shaders)
    target_include_directories(blender-support-render-shaders PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/..")
endif ()
