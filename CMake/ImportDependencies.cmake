include(CPM)

# CPM forwards QUIET to FetchContent_Populate for DOWNLOAD_ONLY packages.
set(import_fetch_quiet QUIET)
if (EACP_VERBOSE_CONFIGURE)
    set(import_fetch_quiet "")
endif ()

CPMAddPackage(
        NAME cgltf
        GITHUB_REPOSITORY jkuhlmann/cgltf
        GIT_TAG 85cd62382dfea638278962690cf515023f33ed00
        DOWNLOAD_ONLY YES
        ${import_fetch_quiet})

# Match eacp/CMake/FindStb.cmake so CPM can reuse its checkout on Linux and web.
CPMAddPackage(
        NAME stb
        GITHUB_REPOSITORY nothings/stb
        GIT_TAG 4e9b368bfc071e97206ea5c6adba68dd0cbf8897
        DOWNLOAD_ONLY YES
        ${import_fetch_quiet})

CPMAddPackage(
        NAME mikktspace
        GITHUB_REPOSITORY mmikk/MikkTSpace
        GIT_TAG 3e895b49d05ea07e4c2133156cfa94369e19e409
        DOWNLOAD_ONLY YES
        ${import_fetch_quiet})
