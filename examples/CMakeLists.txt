# unreal-eve - examples: one small program per feature.
#
# From the repository root:
#   cmake -S . -B build && cmake --build build
#   ctest --test-dir build      (runs every example as a smoke test)
# Most write a picture (.bmp, .ppm) into the current directory; each main names its files.
# Examples that draw text use the FT81x ROM image: rom/ft81x.rom, or the file $EVE_ROM_PATH names.
function(eve_example dir name source)
    add_executable(${name} ${dir}/${source})
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common)
    target_link_libraries(${name} PRIVATE eve::emu)
    target_compile_options(${name} PRIVATE ${EVE_WARNING_FLAGS})
    target_compile_definitions(${name} PRIVATE EVE_EXAMPLE_ROM="${PROJECT_SOURCE_DIR}/rom/ft81x.rom")
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/${dir}
                                             LINKER_LANGUAGE CXX)
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/${dir})
    set_tests_properties(${name} PROPERTIES TIMEOUT ${EVE_TEST_TIMEOUT})
endfunction()

eve_example(01-c-api example_c_api main.c)
eve_example(02-display-list example_display_list main.cpp)
eve_example(03-bitmaps example_bitmaps main.cpp)
eve_example(04-coprocessor example_coprocessor main.cpp)
eve_example(05-images-decoders example_images_decoders main.cpp)
eve_example(06-host-loop example_host_loop main.cpp)
eve_example(07-save-restore example_save_restore main.cpp)
eve_example(08-inspection example_inspection main.cpp)
eve_example(09-firmware-timing example_firmware_timing main.cpp)
eve_example(10-sound example_sound main.cpp)
