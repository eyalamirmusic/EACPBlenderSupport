set(sample_revision 6927e3f720516e33929f0361d564a2c075f4b3d2)
set(sample_root "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/${sample_revision}/Models")
set(sample_directory "${CMAKE_CURRENT_BINARY_DIR}/Assets")
file(MAKE_DIRECTORY "${sample_directory}")
file(WRITE "${sample_directory}/ATTRIBUTION.md" "# Khronos glTF sample assets\n\n")

# An optional fifth argument names the variant file when there is no glTF-Binary.
function(fetch_sample name credit hash license_hash)
    set(url "${sample_root}/${name}")
    set(variant "glTF-Binary/${name}.glb")
    if (ARGC GREATER 4)
        set(variant "${ARGV4}")
    endif ()
    get_filename_component(variant_name "${variant}" NAME)
    file(DOWNLOAD "${url}/${variant}" "${sample_directory}/${variant_name}"
            EXPECTED_HASH "SHA256=${hash}")
    attribute_sample(${name} "${credit}" ${license_hash})
endfunction()

function(attribute_sample name credit license_hash)
    set(url "${sample_root}/${name}")
    set(license "${sample_directory}/${name}.md")
    file(DOWNLOAD "${url}/LICENSE.md" "${license}"
            EXPECTED_HASH "SHA256=${license_hash}")
    file(READ "${license}" terms)
    file(APPEND "${sample_directory}/ATTRIBUTION.md"
            "## [${name}](${url}/README.md) — ${credit}\n\n${terms}\n\n")
endfunction()

# A model whose variant is several files (a .gltf beside its .bin and images),
# fetched into a directory of the model's name: pairs of file name and hash
# follow the variant directory.
function(fetch_sample_files name credit license_hash variant)
    set(files ${ARGN})
    list(LENGTH files count)
    math(EXPR last "${count} - 1")
    foreach (index RANGE 0 ${last} 2)
        math(EXPR hash_index "${index} + 1")
        list(GET files ${index} file_name)
        list(GET files ${hash_index} hash)
        file(DOWNLOAD "${sample_root}/${name}/${variant}/${file_name}"
                "${sample_directory}/${name}/${file_name}"
                EXPECTED_HASH "SHA256=${hash}")
    endforeach ()
    attribute_sample(${name} "${credit}" ${license_hash})
endfunction()

fetch_sample(Box "© 2017 Cesium"
        ed52f7192b8311d700ac0ce80644e3852cd01537e4d62241b9acba023da3d54e
        2759bbffe3b8aebe789958875a098045fe4039eb3e2291ef0fd09c65994bdddc)
fetch_sample(Avocado "Microsoft, 2017"
        ccc9c3ce56423720b09399c2351537207cd5a65f859f9e6e2f30922762f3abd4
        56357fc8277990d763480c4207551cd1f4d58451c6ea5f16d9fdb7d2fa7eb00c)
fetch_sample(SimpleSkin "© 2017 Public (CC0)"
        7d0c3f48d0510d101269cb4fdd3ee035eaada0e04809a0899e0b4cfe8c38e68f
        92caa6f47943c19aaaf413af6e2c201d8dbeebf91e643166edf63b262f988c38
        glTF-Embedded/SimpleSkin.gltf)
fetch_sample(RiggedSimple "© 2017 Cesium"
        3a79dabb67bb0cd598a18d08b954d9d357c27c30672f82ef5d3f4e7fe6ca3401
        4343fbd97e5ecfc4c872a85cb1d755a3006f8848e15135fd6c4534839909bdbb)
fetch_sample(AnimatedMorphCube "© 2017 Public (CC0)"
        214ee56160a50dbf22543a1d66dbf860986e87f0efac3d89feac1359d0e6aeab
        158a0614b84cd26077483730bd105ee62d5a8db2a7e4267db911c77a2ee0717c)
fetch_sample(CesiumMan "© 2017 Cesium"
        b7001eaeea8254bd44773bcd247e78696d94169388fbb2a1800fc69434e777d9
        709e02749c7c904c480d98f883cae63046f589031b5f22249544b13c159eedf6)
fetch_sample(Fox "© 2014 Public (CC0), rigging and animation © 2014 tomkranis, glTF conversion © 2017 AsoboStudio and scurest (CC-BY 4.0)"
        d97044e701822bac5a62696459b27d7b375aada5de8574ed4362edbba94771f7
        9ddaa2edd6a8f72117eec9709d38cd7d284f61f77752d342c32c828e61f78eae)
fetch_sample(MorphStressTest "© 2021 Analytical Graphics, Inc., by Ed Mackey (CC-BY 4.0)"
        005f1d9dd938c553a506d6bf3d21830fc3f2ec3a199d9332e9a625baf7342bef
        7f77d7751fb91d2e07899147ac1a4aaa380768dd1ec3d3716765591c59209750)

# The Phase 3 material models. DamagedHelmet (part CC-BY-NC 4.0) and Duck (SCEA
# Shared Source) are left out: only CC0 and CC-BY models are fetched.
fetch_sample(BoxTextured "© 2017 Cesium (CC-BY 4.0)"
        b510eca2e2ef33f62f9ed57d6e7ce2d10ebb2bdebc4a8e59d347719ba81abdf4
        2dc0e20b0847f06c8156878facbd3521ca6876451a6a807cc398545d9d0a83dd)
fetch_sample(MetalRoughSpheres "© 2017 Analytical Graphics, Inc., by Ed Mackey (CC-BY 4.0)"
        450c05557b0823a10835e32c05caf77a7b175eba94516555c1c9bb084f563f01
        3fb5f670bda1b4a02382c61a92cfd3f85ff744dffa3cd203ec0fc734ab8623fc)
fetch_sample(NormalTangentMirrorTest "© 2018 Analytical Graphics, Inc., by Ed Mackey (CC-BY 4.0)"
        31ce5f3c873fc55531a17ccacf001e3d1d482a508695aa826fa79cc196e0ce78
        048b704438cc7ece1920d7593931b6742bd8796ca97dd27a8a848e97e9d90eb5)
fetch_sample(AlphaBlendModeTest "© 2018 Analytical Graphics, Inc., by Ed Mackey (CC-BY 4.0)"
        37c3577d143071b42dd46e9d942b157837eb25c6340112171d7faecaa987b14e
        9f7fca74f2c1da063520099e41854e237cd0874a7a0bcfb5b93f1d0e6d9ce268)
fetch_sample_files(TextureTransformTest "© 2018 Microsoft (CC0)"
        93e698e0f4c7bca4f51e71a3b989acc488be5e069ed724074ae58947ced3ff83
        glTF
        TextureTransformTest.gltf c22c8c6c96c0ea4bcbb9b47ea245a093c5ef59acc5fd425effa4c00da4cdf164
        TextureTransformTest.bin d0cdd23f2fa0996a0db99d4932fb9912a51a34e27c8bf832d072dc856ee9a7af
        Arrow.png 5df5b251fed0ac306cf859a30b59a4953d152483a4bed2b84e5bba1c667a1e64
        Correct.png 3a14b12635ebbcee3ea427fbdb4d20da73e4740ec7a51683d700a2d6b4b7861a
        Error.png 8d1032ef535a5c379bf78f9f565d3180ee3fc2d1cfef6892dee6e567728b619c
        NotSupported.png 1fbdeca7e5c105d677a39578e4bab82b89c8aa9f406ee681ede05635ea0f8c74
        UV.png ac37ff52fe06a4c8c35ad4e1e7e8da039dfa8afc9b629d40a44ca8b8cfe9d03d)

target_compile_definitions(BlenderSupportTests PRIVATE
        BLENDER_SAMPLE_DIRECTORY="${sample_directory}")
