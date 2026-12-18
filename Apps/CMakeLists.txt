set(CMAKE_FOLDER Examples)

include(WebPages)

# iOS, Android and the web start an app with no path to a file and no source
# tree beside it, so there a demo carries its default model inside itself
# (eacp_models_bundle_assets), read back with EACPModels::bundledAssetFile.
set(EACP_MODELS_ASSET_DIRECTORY "${PROJECT_SOURCE_DIR}/Assets")

set(apps BlocksScene)

# These draw through the PBR renderer, which EACP_MODELS_BUILD_RENDER can
# leave out.
if (TARGET eacp-models-render)
    list(APPEND apps AnimatedCharacter ClockworkWorkshop LitScene MaterialShowcase
            Viewer)
endif ()

# On the web web-pages writes each demo as one self-contained page, listed by
# an index.html beside them, to <build>/WebPages.
foreach (app IN LISTS apps)
    add_subdirectory(${app})
    eacp_models_web_single_page(${app})
endforeach ()

eacp_models_web_write_page_index("EACPModels demos")

# The vault Assets/src/Vault.py generates, for the Vault demo to come: exported
# at build time where Blender is found (else the committed Assets/Vault.glb is
# used). The demo takes these lines over, embedding the export in itself.
add_custom_target(VaultAsset ALL)
blender_export_assets(VaultAsset
        DIRECTORY "${EACP_MODELS_ASSET_DIRECTORY}/src"
        SOURCES Vault.py
        OUTPUT_DIR "${EACP_MODELS_ASSET_DIRECTORY}")
