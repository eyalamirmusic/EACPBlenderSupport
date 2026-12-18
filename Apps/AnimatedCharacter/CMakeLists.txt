eacp_add_app(AnimatedCharacter
        Main.cpp
        CharacterView.cpp
        HeadlessCheck.cpp
        BUNDLE_ID com.eacpblendersupport.animatedcharacter
        DISPLAY_NAME "Animated Character"
        DESCRIPTION "Plays, scrubs and crossfades the clips of a skinned glTF character.")

target_link_libraries(AnimatedCharacter PRIVATE blender-support-render)
set_target_properties(AnimatedCharacter PROPERTIES MACOSX_BUNDLE TRUE)

# The default character comes from the Khronos samples the tests fetch
# (CMake/SampleAssets.cmake); without them the app shows a built-in strip. iOS,
# Android and the web carry the repository's Blender-made rig instead.
if (IOS OR ANDROID OR EMSCRIPTEN)
    blender_bundle_assets(AnimatedCharacter
            DIRECTORY "${BLENDER_SUPPORT_ASSET_DIRECTORY}"
            FILES TwoBoneRig.glb)
else ()
    target_compile_definitions(AnimatedCharacter PRIVATE
            BLENDER_SAMPLE_DIRECTORY="${PROJECT_BINARY_DIR}/Tests/Assets")
endif ()

eacp_set_gui_subsystem(AnimatedCharacter)
set_default_target_setting(AnimatedCharacter)
