include(ImportDependencies)

# Compile third-party C sources separately from the project's C++ settings.
add_library(blender-import-dependencies OBJECT
        Import/Cgltf.c
        "${mikktspace_SOURCE_DIR}/mikktspace.c")

target_include_directories(blender-import-dependencies SYSTEM PUBLIC
        "${cgltf_SOURCE_DIR}"
        "${mikktspace_SOURCE_DIR}"
        "${stb_SOURCE_DIR}")

add_library(blender-support STATIC)

target_sources(blender-support PRIVATE
        Import/GltfImporter.cpp
        Import/GltfMaterials.cpp
        Import/GltfMeshes.cpp
        Import/GltfScene.cpp
        Import/ImageDecode.cpp
        Lighting/Directions.cpp
        Lighting/HdrImage.cpp
        Lighting/NeutralEnvironment.cpp
        Lighting/SpecularBrdf.cpp
        Lighting/SphericalHarmonics.cpp
        ModelFormat.cpp
        Scene/PunctualLights.cpp)

# The include root is Lib/, so code spells its includes
# <BlenderSupport/BlenderSupport.h>, the same shape as eacp's <eacp/GPU/GPU.h>.
target_include_directories(blender-support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")

target_link_libraries(blender-support PUBLIC eacp-core PRIVATE blender-import-dependencies)

set_default_target_setting(blender-support)
add_ide_sources(blender-support)
