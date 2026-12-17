eacp_add_app(MaterialShowcase
        Main.cpp
        ExtensionGallery.cpp
        BUNDLE_ID com.eacpblendersupport.materialshowcase
        DISPLAY_NAME "Material Showcase"
        DESCRIPTION "Spheres sweeping metallic, roughness and the KHR_materials_* extensions under image-based lighting.")

target_link_libraries(MaterialShowcase PRIVATE blender-support-render)
set_target_properties(MaterialShowcase PROPERTIES MACOSX_BUNDLE TRUE)

eacp_set_gui_subsystem(MaterialShowcase)
set_default_target_setting(MaterialShowcase)
