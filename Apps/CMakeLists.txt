set(CMAKE_FOLDER Examples)

include(WebPages)

# iOS, Android and the web start an app with no path to a file and no source
# tree beside it, so there a demo carries its default model inside itself
# (blender_bundle_assets), read back with BlenderSupport::bundledAssetFile.
set(BLENDER_SUPPORT_ASSET_DIRECTORY "${PROJECT_SOURCE_DIR}/Assets")

set(apps BlocksScene)

# These draw through the PBR renderer, which BLENDER_SUPPORT_BUILD_RENDER can
# leave out.
if (TARGET blender-support-render)
    list(APPEND apps AnimatedCharacter ClockworkWorkshop LitScene MaterialShowcase
            Viewer)
endif ()

# On the web web-pages writes each demo as one self-contained page, listed by
# an index.html beside them, to <build>/WebPages.
foreach (app IN LISTS apps)
    add_subdirectory(${app})
    blender_web_single_page(${app})
endforeach ()

blender_web_write_page_index("EACPBlenderSupport demos")
