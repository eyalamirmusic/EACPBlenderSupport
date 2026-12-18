set(CMAKE_FOLDER Examples)

# iOS and Android start an app with no path to a file and no source tree
# beside it, so there a demo carries its default model inside itself
# (blender_bundle_assets), read back with BlenderSupport::bundledAssetFile.
set(BLENDER_SUPPORT_ASSET_DIRECTORY "${PROJECT_SOURCE_DIR}/Assets")

add_subdirectory(BlocksScene)

# These draw through the PBR renderer, which BLENDER_SUPPORT_BUILD_RENDER can
# leave out.
if (TARGET blender-support-render)
    add_subdirectory(AnimatedCharacter)
    add_subdirectory(ClockworkWorkshop)
    add_subdirectory(LitScene)
    add_subdirectory(MaterialShowcase)
    add_subdirectory(Viewer)
endif ()
