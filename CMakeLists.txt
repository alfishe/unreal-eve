# unreal-eve - FT812 (EVE) graphics controller emulation: a static C++17 library with a
# plain C API.
#
# Embedded use:   add_subdirectory(3rdparty/unreal-eve)
#                 target_link_libraries(host PRIVATE eve::emu)
# Standalone:     cmake -S . -B build && cmake --build build
#                 ctest --test-dir build    # runs the examples
# Installed:      cmake --install build --prefix <dir>
#                 find_package(eve) in the host, then link eve::emu
cmake_minimum_required(VERSION 3.16)
project(eve-emu VERSION 0.1.0 LANGUAGES CXX C)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(EVE_TOP_LEVEL ON)
else()
    set(EVE_TOP_LEVEL OFF)
endif()

set(EVE_DECODER_INFLATE "BUILTIN" CACHE STRING "zlib inflate: BUILTIN or EXTERNAL")
set(EVE_DECODER_PNG     "BUILTIN" CACHE STRING "PNG: BUILTIN or EXTERNAL")
set(EVE_DECODER_JPEG    "BUILTIN" CACHE STRING "baseline JPEG: BUILTIN or EXTERNAL")
set_property(CACHE EVE_DECODER_INFLATE EVE_DECODER_PNG EVE_DECODER_JPEG
             PROPERTY STRINGS BUILTIN EXTERNAL)
option(EVE_BUILD_EXAMPLES "Build the examples/ programs (ctest runs them)" ${EVE_TOP_LEVEL})
option(EVE_INSTALL "Generate the install rules and the eve package files" ${EVE_TOP_LEVEL})
option(EVE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors in the library's own sources" OFF)
option(EVE_SIMD "Use the NEON / SSE2 kernels (OFF: the plain C++ fallback, same results)" ON)

foreach(kind INFLATE PNG JPEG)
    if(NOT EVE_DECODER_${kind} STREQUAL "BUILTIN" AND NOT EVE_DECODER_${kind} STREQUAL "EXTERNAL")
        message(FATAL_ERROR "EVE_DECODER_${kind} must be BUILTIN or EXTERNAL, not '${EVE_DECODER_${kind}}'")
    endif()
endforeach()

if(EVE_TOP_LEVEL)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    # Single-config generators: default to an optimised build (drawing is many times
    # slower unoptimised).
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    endif()
endif()

include(GNUInstallDirs)

# --- Warning flags for the library's own sources and the examples -----------------------
set(EVE_WARNING_FLAGS)
if(MSVC)
    list(APPEND EVE_WARNING_FLAGS /W4 /utf-8)
    if(EVE_WARNINGS_AS_ERRORS)
        list(APPEND EVE_WARNING_FLAGS /WX)
    endif()
else()
    list(APPEND EVE_WARNING_FLAGS -Wall -Wextra -Wshadow -Wconversion)
    if(EVE_WARNINGS_AS_ERRORS)
        list(APPEND EVE_WARNING_FLAGS -Werror)
    endif()
endif()

# No fused multiply-add in the library: the same floating-point results (antialiasing
# coverage) on every platform. MSVC does not contract by default.
set(EVE_FP_FLAGS)
if(NOT MSVC)
    list(APPEND EVE_FP_FLAGS -ffp-contract=off)
endif()

# Vendored decoders are compiled with their warnings off: they are kept as released.
if(MSVC)
    set(EVE_VENDOR_FLAGS /W0)
else()
    set(EVE_VENDOR_FLAGS -w)
endif()

set(EVE_SOURCES
    src/eve-chip.cpp
    src/eve-spi.cpp
    src/eve-memory.cpp
    src/eve-registers.cpp
    src/eve-timing.cpp
    src/eve-dl.cpp
    src/eve-async.cpp
    src/eve-aa-table.cpp
    src/eve-raster.cpp
    src/eve-bitmap.cpp
    src/eve-pixel.cpp
    src/eve-output.cpp
    src/eve-copro.cpp
    src/eve-copro-mem.cpp
    src/eve-copro-matrix.cpp
    src/eve-copro-text.cpp
    src/eve-copro-widgets.cpp
    src/eve-copro-touch.cpp
    src/eve-copro-calibrate.cpp
    src/eve-pins.cpp
    src/eve-touch.cpp
    src/eve-copro-logo.cpp
    src/eve-copro-media.cpp
    src/eve-copro-timing.cpp
    src/eve-copro-inflate.cpp
    src/eve-copro-image.cpp
    src/eve-copro-jpeg.cpp
    src/eve-copro-video.cpp
    src/eve-copro-png.cpp
    src/eve-jpeg.cpp
    src/eve-audio.cpp
    src/eve-audio-synth.cpp
    src/eve-state.cpp
    src/eve-debug.cpp
    src/eve-decoders.cpp
    src/eve-profile.cpp
)

set(EVE_VENDOR_SOURCES)
if(EVE_DECODER_INFLATE STREQUAL "BUILTIN")
    list(APPEND EVE_VENDOR_SOURCES src/eve-vendor-tinfl.c)
endif()
if(EVE_DECODER_PNG STREQUAL "BUILTIN" OR EVE_DECODER_JPEG STREQUAL "BUILTIN")
    list(APPEND EVE_VENDOR_SOURCES src/eve-vendor-stb.cpp)
endif()
set_source_files_properties(${EVE_VENDOR_SOURCES} PROPERTIES COMPILE_OPTIONS "${EVE_VENDOR_FLAGS}")

add_library(eve-emu STATIC ${EVE_SOURCES} ${EVE_VENDOR_SOURCES})
add_library(eve::emu ALIAS eve-emu)
target_include_directories(eve-emu
    PUBLIC  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/vendor
            ${CMAKE_CURRENT_SOURCE_DIR}/vendor/config)
target_compile_features(eve-emu PUBLIC cxx_std_17)
# The renderer thread of EveSetAsyncDrawing and the line workers of EveSetDrawThreads
find_package(Threads REQUIRED)
target_link_libraries(eve-emu PUBLIC Threads::Threads)
if(NOT EVE_SIMD)
    target_compile_definitions(eve-emu PRIVATE EVE_NO_SIMD=1)
endif()
target_compile_definitions(eve-emu PUBLIC
    EVE_HAS_BUILTIN_INFLATE=$<STREQUAL:${EVE_DECODER_INFLATE},BUILTIN>
    EVE_HAS_BUILTIN_PNG=$<STREQUAL:${EVE_DECODER_PNG},BUILTIN>
    EVE_HAS_BUILTIN_JPEG=$<STREQUAL:${EVE_DECODER_JPEG},BUILTIN>)
foreach(src ${EVE_SOURCES})
    set_property(SOURCE ${src} APPEND PROPERTY COMPILE_OPTIONS ${EVE_WARNING_FLAGS} ${EVE_FP_FLAGS})
endforeach()
set_target_properties(eve-emu PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON
                                         EXPORT_NAME emu)

# --- Symbol check: the archive exports only Eve* symbols ---------------------------------
# Nothing of the vendored decoders reaches the host's link. `ctest` runs the check when
# the examples are built.
if(NOT MSVC)
    find_program(EVE_NM_TOOL NAMES ${CMAKE_NM} nm)
    if(EVE_NM_TOOL)
        add_custom_target(eve-check-symbols
            COMMAND ${CMAKE_COMMAND} -DNM=${EVE_NM_TOOL} -DARCHIVE=$<TARGET_FILE:eve-emu>
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckSymbols.cmake
            DEPENDS eve-emu
            COMMENT "Checking that eve-emu exports only Eve* symbols")
    endif()
endif()

# --- Install -----------------------------------------------------------------------------
# The library, the public headers (include/eve), the exported target eve::emu and the
# package files find_package(eve) reads. The version is compatible within one minor
# release while the major is 0.
if(EVE_INSTALL)
    include(CMakePackageConfigHelpers)
    set(_eve_cmake_dir ${CMAKE_INSTALL_LIBDIR}/cmake/eve)
    install(TARGETS eve-emu EXPORT eve-targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(DIRECTORY include/eve DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(EXPORT eve-targets NAMESPACE eve:: DESTINATION ${_eve_cmake_dir})
    configure_package_config_file(cmake/eve-config.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/eve-config.cmake
        INSTALL_DESTINATION ${_eve_cmake_dir})
    write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/eve-config-version.cmake
        COMPATIBILITY SameMinorVersion)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/eve-config.cmake ${CMAKE_CURRENT_BINARY_DIR}/eve-config-version.cmake
        DESTINATION ${_eve_cmake_dir})
endif()

# --- Examples and checks -----------------------------------------------------------------
# The examples double as smoke tests: `ctest` runs each one and fails on a non-zero exit.
# Per-test limit in seconds, after which CTest kills a test.
set(EVE_TEST_TIMEOUT 300 CACHE STRING "Seconds after which CTest kills a test")
if(EVE_BUILD_EXAMPLES)
    enable_testing()
    add_subdirectory(examples)
    if(TARGET eve-check-symbols)
        add_test(NAME eve_symbols
            COMMAND ${CMAKE_COMMAND} -DNM=${EVE_NM_TOOL} -DARCHIVE=$<TARGET_FILE:eve-emu>
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckSymbols.cmake)
    endif()
endif()

# The package as a host sees it: `ctest` installs the build into a folder of the build
# tree, then configures, builds and runs a small host that finds it with find_package(eve)
# (cmake/package-check).
if(EVE_INSTALL AND EVE_BUILD_EXAMPLES)
    add_test(NAME eve_package
        COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR} -DCONFIG=$<CONFIG>
                -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/cmake/package-check
                -DWORK_DIR=${CMAKE_BINARY_DIR}/package-check
                -DGENERATOR=${CMAKE_GENERATOR} -DPLATFORM=${CMAKE_GENERATOR_PLATFORM}
                -DCC=${CMAKE_C_COMPILER} -DCXX=${CMAKE_CXX_COMPILER}
                -DC_FLAGS=${CMAKE_C_FLAGS} -DCXX_FLAGS=${CMAKE_CXX_FLAGS}
                -DLINKER_FLAGS=${CMAKE_EXE_LINKER_FLAGS}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_package.cmake)
    set_tests_properties(eve_package PROPERTIES TIMEOUT ${EVE_TEST_TIMEOUT})
endif()
