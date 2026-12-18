# eacp_models_bundle_assets(<target> [ALL_PLATFORMS] [DIRECTORY <dir>] FILES <file>...)
#
# Embeds files in a target, read back at run time with
# EACPModels::bundledAssetFile(<file name>) (Files/BundledAssets.h). iOS,
# Android and the web start an app with no path to a file and no source tree
# beside it, so by default the files go in only there; ALL_PLATFORMS embeds
# them everywhere. Relative files are found in DIRECTORY, else the calling
# directory. A file is looked up by its name without folders, so names must
# be unique. Call it once per target.
function(eacp_models_bundle_assets target)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "ALL_PLATFORMS" "DIRECTORY" "FILES")

    if (NOT ARG_ALL_PLATFORMS AND NOT IOS AND NOT ANDROID AND NOT EMSCRIPTEN)
        return()
    endif ()

    if (NOT ARG_DIRECTORY)
        set(ARG_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif ()

    set(files "")

    foreach (asset IN LISTS ARG_FILES)
        cmake_path(ABSOLUTE_PATH asset BASE_DIRECTORY "${ARG_DIRECTORY}")
        list(APPEND files "${asset}")
    endforeach ()

    res_embed_add(${target}
            FILES ${files}
            NAMESPACE EACPModelsBundledAssets
            CATEGORY EACPModelsBundledAssets)
endfunction()
