eacp_add_app(LitScene
        Main.cpp
        HeadlessCheck.cpp
        LitSceneView.cpp
        BUNDLE_ID com.eacpblendersupport.litscene
        DISPLAY_NAME "Lit Scene"
        DESCRIPTION "A room lit by punctual lights with shadows, and a camera fly-through.")

target_link_libraries(LitScene PRIVATE blender-support-render)
set_target_properties(LitScene PROPERTIES MACOSX_BUNDLE TRUE)

# The room comes from the repository's own assets (Assets/LitRoom.glb).
target_compile_definitions(LitScene PRIVATE
        BLENDER_OWN_ASSET_DIRECTORY="${PROJECT_SOURCE_DIR}/Assets")

eacp_set_gui_subsystem(LitScene)
set_default_target_setting(LitScene)
