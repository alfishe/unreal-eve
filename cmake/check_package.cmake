# unreal-eve - the installed package as a host sees it (the eve_package test).
# Installs the build in BUILD_DIR into WORK_DIR/prefix, then configures,
# builds and tests the host in SOURCE_DIR against it with the same generator,
# platform, compilers and flags. Any step that fails fails the test.
foreach(v BUILD_DIR SOURCE_DIR WORK_DIR GENERATOR CC CXX)
    if (NOT DEFINED ${v})
        message(FATAL_ERROR "check_package.cmake: ${v} not set")
    endif()
endforeach()

function(run_step what)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE rc)
    if (NOT rc EQUAL 0)
        message(FATAL_ERROR "${what} failed (${rc})")
    endif()
endfunction()

set(prefix ${WORK_DIR}/prefix)
set(build ${WORK_DIR}/build)
file(REMOVE_RECURSE ${WORK_DIR})

set(config_args)
if (CONFIG)
    set(config_args --config ${CONFIG})
endif()
run_step("install" ${CMAKE_COMMAND} --install ${BUILD_DIR} --prefix ${prefix} ${config_args})

set(configure ${CMAKE_COMMAND} -S ${SOURCE_DIR} -B ${build} -G ${GENERATOR}
    -DCMAKE_PREFIX_PATH=${prefix} -DCMAKE_C_COMPILER=${CC} -DCMAKE_CXX_COMPILER=${CXX}
    "-DCMAKE_C_FLAGS=${C_FLAGS}"
    "-DCMAKE_CXX_FLAGS=${CXX_FLAGS}" "-DCMAKE_EXE_LINKER_FLAGS=${LINKER_FLAGS}")
if (PLATFORM)
    list(APPEND configure -A ${PLATFORM})
endif()
if (CONFIG)
    list(APPEND configure -DCMAKE_BUILD_TYPE=${CONFIG})
endif()
run_step("configure the host" ${configure})
run_step("build the host" ${CMAKE_COMMAND} --build ${build} ${config_args})
set(test_args)
if (CONFIG)
    set(test_args -C ${CONFIG})
endif()
run_step("run the host" ${CMAKE_CTEST_COMMAND} --test-dir ${build} ${test_args} --output-on-failure)
