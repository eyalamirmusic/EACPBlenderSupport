# Runs one test suite on the Android device or emulator adb reaches, from
# /data/local/tmp, with the directories the suite reads pushed beside it at
# the paths Tests/CMakeLists.txt compiled into it. cmake -P with:
#   ADB         adb
#   SUITE       the suite's executable on the host
#   DEVICE_ROOT the directory on the device (android_test_root)
#   ASSETS      the repository's Assets
#   SAMPLES     the fetched Khronos samples (optional)
#   GOLDENS     Tests/Goldens (optional)

function(run_adb)
    execute_process(COMMAND "${ADB}" ${ARGN} RESULT_VARIABLE result)

    if (NOT result EQUAL 0)
        message(FATAL_ERROR "adb ${ARGN} failed (${result})")
    endif ()
endfunction()

function(push_directory local remote)
    if (local AND IS_DIRECTORY "${local}")
        run_adb(push "${local}" "${DEVICE_ROOT}/${remote}")
    endif ()
endfunction()

get_filename_component(suite_name "${SUITE}" NAME)

run_adb(shell rm -rf "${DEVICE_ROOT}")
run_adb(shell mkdir -p "${DEVICE_ROOT}")
push_directory("${ASSETS}" Assets)
push_directory("${SAMPLES}" Samples)
push_directory("${GOLDENS}" Goldens)
run_adb(push "${SUITE}" "${DEVICE_ROOT}/${suite_name}")
run_adb(shell chmod +x "${DEVICE_ROOT}/${suite_name}")

execute_process(
        COMMAND "${ADB}" shell "cd ${DEVICE_ROOT} && ./${suite_name}"
        RESULT_VARIABLE result)

if (NOT result EQUAL 0)
    message(FATAL_ERROR "${suite_name} failed on the device (${result})")
endif ()
