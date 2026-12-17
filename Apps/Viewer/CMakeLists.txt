eacp_add_app(Viewer Main.cpp
        BUNDLE_ID com.eacpblendersupport.viewer
        DISPLAY_NAME "Blender Model Viewer"
        DESCRIPTION "A GPU view that will show a model exported from Blender.")

target_link_libraries(Viewer PRIVATE blender-support-render)
set_target_properties(Viewer PROPERTIES MACOSX_BUNDLE TRUE)
blender_bundle_assets(Viewer
        DIRECTORY "${BLENDER_SUPPORT_ASSET_DIRECTORY}"
        FILES MultiMaterial.glb)

eacp_set_gui_subsystem(Viewer)
set_default_target_setting(Viewer)
