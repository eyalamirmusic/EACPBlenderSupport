set(sample_revision 6927e3f720516e33929f0361d564a2c075f4b3d2)
set(sample_root "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/${sample_revision}/Models")
set(sample_directory "${CMAKE_CURRENT_BINARY_DIR}/Assets")
file(MAKE_DIRECTORY "${sample_directory}")
file(WRITE "${sample_directory}/ATTRIBUTION.md" "# Khronos glTF sample assets\n\n")

function(fetch_sample name credit hash license_hash)
    set(url "${sample_root}/${name}")
    file(DOWNLOAD "${url}/glTF-Binary/${name}.glb" "${sample_directory}/${name}.glb"
            EXPECTED_HASH "SHA256=${hash}")
    set(license "${sample_directory}/${name}.md")
    file(DOWNLOAD "${url}/LICENSE.md" "${license}"
            EXPECTED_HASH "SHA256=${license_hash}")
    file(READ "${license}" terms)
    file(APPEND "${sample_directory}/ATTRIBUTION.md"
            "## [${name}](${url}/README.md) — ${credit}\n\n${terms}\n\n")
endfunction()

fetch_sample(Box "© 2017 Cesium"
        ed52f7192b8311d700ac0ce80644e3852cd01537e4d62241b9acba023da3d54e
        2759bbffe3b8aebe789958875a098045fe4039eb3e2291ef0fd09c65994bdddc)
fetch_sample(Avocado "Microsoft, 2017"
        ccc9c3ce56423720b09399c2351537207cd5a65f859f9e6e2f30922762f3abd4
        56357fc8277990d763480c4207551cd1f4d58451c6ea5f16d9fdb7d2fa7eb00c)

target_compile_definitions(BlenderSupportTests PRIVATE
        BLENDER_SAMPLE_DIRECTORY="${sample_directory}")
