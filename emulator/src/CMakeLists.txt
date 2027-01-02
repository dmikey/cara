# Modified for Cara on 2026-11-12; see NOTICE for attribution.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJCXX)
    option(CARA_IOS_PRIVATE_DLP "Private Apple Nearby Download Play guest (development only)" OFF)
endif()

option(CARA_FASTINTERP_SKIP_UNCHANGED_NRU
    "Skip redundant replacement writes on eight-way secondary hits" OFF)
if(CARA_FASTINTERP_SKIP_UNCHANGED_NRU)
    add_compile_definitions(CARA_FASTINTERP_SKIP_UNCHANGED_NRU=1)
endif()

# Enable modules to include each other's files
include_directories(. "${CMAKE_CURRENT_BINARY_DIR}")
if(CARA_FASTINTERP_COMPACT_DECODED)
    set(CARA_FASTINTERP_COMPACT_DECODED_VALUE 1)
else()
    set(CARA_FASTINTERP_COMPACT_DECODED_VALUE 0)
endif()
configure_file(core/arm/fastinterp/fastinterp_decoded_layout_config.h.in
    "${CMAKE_CURRENT_BINARY_DIR}/fastinterp_decoded_layout_config.h" @ONLY)

# CMake seems to only define _DEBUG on Windows
set_property(DIRECTORY APPEND PROPERTY
    COMPILE_DEFINITIONS $<$<CONFIG:Debug>:_DEBUG> $<$<NOT:$<CONFIG:Debug>>:NDEBUG>)

# Set compilation flags
if (MSVC)
    set(CMAKE_CONFIGURATION_TYPES Debug Release CACHE STRING "" FORCE)

    # Silence "deprecation" warnings
    add_definitions(-D_CRT_SECURE_NO_WARNINGS -D_CRT_NONSTDC_NO_DEPRECATE -D_SCL_SECURE_NO_WARNINGS)

    # Avoid windows.h junk
    add_definitions(-DNOMINMAX)

    # Avoid windows.h from including some usually unused libs like winsocks.h, since this might cause some redefinition errors.
    add_definitions(-DWIN32_LEAN_AND_MEAN)

    # Ensure that projects build with Unicode support.
    add_definitions(-DUNICODE -D_UNICODE)

    # /W3                 - Level 3 warnings
    # /MP                 - Multi-threaded compilation
    # /Zi                 - Output debugging information
    # /Zo                 - Enhanced debug info for optimized builds
    # /permissive-        - Enables stricter C++ standards conformance checks
    # /EHsc               - C++-only exception handling semantics
    # /volatile:iso       - Use strict standards-compliant volatile semantics.
    # /Zc:externConstexpr - Allow extern constexpr variables to have external linkage, like the standard mandates
    # /Zc:inline          - Let codegen omit inline functions in object files
    # /Zc:throwingNew     - Let codegen assume `operator new` (without std::nothrow) will never return null
    add_compile_options(
        /W3
        /MP
        /Zi
        /Zo
        /permissive-
        /EHsc
        /volatile:iso
        /Zc:externConstexpr
        /Zc:inline
        /Zc:throwingNew
    )

    # /GS- - No stack buffer overflow checks
    add_compile_options("$<$<CONFIG:Release>:/GS->")

    set(CMAKE_EXE_LINKER_FLAGS_DEBUG   "/DEBUG /MANIFEST:NO" CACHE STRING "" FORCE)
    set(CMAKE_EXE_LINKER_FLAGS_RELEASE "/DEBUG /MANIFEST:NO /INCREMENTAL:NO /OPT:REF,ICF" CACHE STRING "" FORCE)
else()
    add_compile_options(
        -Wall
        -Wno-attributes
    )

    if (APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL Clang)
        add_compile_options("-stdlib=libc++")
    endif()

    # Set file offset size to 64 bits.
    #
    # On modern Unixes, this is typically already the case. The lone exception is
    # glibc, which may default to 32 bits. glibc allows this to be configured
    # by setting _FILE_OFFSET_BITS.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR MINGW)
        add_definitions(-D_FILE_OFFSET_BITS=64)
    endif()

    if (MINGW)
        add_definitions(-DMINGW_HAS_SECURE_API)
        if (COMPILE_WITH_DWARF)
            add_compile_options("-gdwarf")
        endif()

        if (MINGW_STATIC_BUILD)
            add_definitions(-DQT_STATICPLUGIN)
            add_compile_options("-static")
        endif()
    endif()

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR MINGW)
        # GNU ar: Create thin archive files.
        # Requires binutils-2.19 or later.
        set(CMAKE_C_ARCHIVE_CREATE   "<CMAKE_AR> qcTP <TARGET> <LINK_FLAGS> <OBJECTS>")
        set(CMAKE_C_ARCHIVE_APPEND   "<CMAKE_AR> qTP  <TARGET> <LINK_FLAGS> <OBJECTS>")
        set(CMAKE_CXX_ARCHIVE_CREATE "<CMAKE_AR> qcTP <TARGET> <LINK_FLAGS> <OBJECTS>")
        set(CMAKE_CXX_ARCHIVE_APPEND "<CMAKE_AR> qTP  <TARGET> <LINK_FLAGS> <OBJECTS>")
    endif()
endif()

add_subdirectory(common)
add_subdirectory(core)
add_subdirectory(video_core)
add_subdirectory(audio_core)
add_subdirectory(network)
add_subdirectory(input_common)

if(NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_subdirectory(tests)
endif()

if (ENABLE_SDL2)
    add_subdirectory(cara)
endif()

if (ENABLE_QT)
    add_subdirectory(cara_qt)
endif()
if (ANDROID)
    add_subdirectory(android/jni)
elseif(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_subdirectory(dedicated_room)
endif()

if (ENABLE_WEB_SERVICE)
    add_subdirectory(web_service)
endif()

# This layout witness requires no renderer or window context.
if ((CARA_SOFTWARE_PRESENTATION OR CARA_MAC_SDL_DEV_HOST) AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_executable(cara-android-dual-display-plan-self-test ../../tests/android_dual_display_plan_test.cpp)
    target_include_directories(cara-android-dual-display-plan-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME cara-android-dual-display-plan COMMAND cara-android-dual-display-plan-self-test)
    add_executable(cara-android-atlas-uniform-policy-self-test ../../tests/android_atlas_uniform_policy_test.cpp)
    target_include_directories(cara-android-atlas-uniform-policy-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME cara-android-atlas-uniform-policy COMMAND cara-android-atlas-uniform-policy-self-test)
    add_executable(cara-ios-rewind-self-test ../../tests/ios_rewind_test.cpp)
    target_compile_options(cara-ios-rewind-self-test PRIVATE -UNDEBUG)
    target_include_directories(cara-ios-rewind-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-ios-rewind-self-test PRIVATE libzstd_static)
    add_test(NAME cara-ios-rewind COMMAND cara-ios-rewind-self-test)
    add_executable(cara-y2r-neon-self-test ../../tests/y2r_neon_test.cpp)
    target_include_directories(cara-y2r-neon-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(cara-y2r-neon-self-test PRIVATE -UNDEBUG)
    add_test(NAME cara-y2r-neon COMMAND cara-y2r-neon-self-test)
    set_tests_properties(cara-y2r-neon PROPERTIES SKIP_RETURN_CODE 77)
    add_executable(cara-ios-pipeline-cache-self-test ../../tests/ios_pipeline_cache_test.cpp)
    target_compile_options(cara-ios-pipeline-cache-self-test PRIVATE -UNDEBUG)
    if (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        add_executable(cara-rom-read-ahead-self-test ../../tests/rom_read_ahead_test.cpp)
        target_include_directories(cara-rom-read-ahead-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_compile_options(cara-rom-read-ahead-self-test PRIVATE -UNDEBUG)
    endif()
    add_executable(cara-fastinterp-decoded-record-self-test ../../tests/fastinterp_decoded_record_test.cpp)
    target_include_directories(cara-fastinterp-decoded-record-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-guest-fs-host-failure-self-test guest_fs_host_failure_self_test.cpp)
    target_link_libraries(cara-guest-fs-host-failure-self-test PRIVATE core common ${PLATFORM_LIBRARIES} Threads::Threads)
    add_test(NAME cara-guest-fs-host-failure COMMAND cara-guest-fs-host-failure-self-test)
    add_executable(cara-save-archive-relocation-self-test save_archive_relocation_self_test.cpp)
    target_link_libraries(cara-save-archive-relocation-self-test PRIVATE core common ${PLATFORM_LIBRARIES} Threads::Threads)
    add_executable(cara-encrypted-playback-core-self-test ../../tests/encrypted_playback_core_test.cpp)
    target_compile_options(cara-encrypted-playback-core-self-test PRIVATE -UNDEBUG)
    target_link_libraries(cara-encrypted-playback-core-self-test PRIVATE core common cryptopp ${PLATFORM_LIBRARIES} Threads::Threads)
    add_executable(cara-cia-crypto-stream-self-test ../../tests/cia_crypto_stream_test.cpp)
    target_compile_options(cara-cia-crypto-stream-self-test PRIVATE -UNDEBUG)
    target_link_libraries(cara-cia-crypto-stream-self-test PRIVATE common cryptopp ${PLATFORM_LIBRARIES} Threads::Threads)
    add_test(NAME cara-cia-crypto-stream COMMAND cara-cia-crypto-stream-self-test)
    add_executable(cara-zip-rom-self-test ../../tests/zip_rom_test.cpp)
    target_link_libraries(cara-zip-rom-self-test PRIVATE common ${PLATFORM_LIBRARIES} Threads::Threads)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if (Python3_Interpreter_FOUND)
        add_test(NAME cara-encrypted-playback-core
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/encrypted_playback_core_test.py"
                $<TARGET_FILE:cara-encrypted-playback-core-self-test>)
        add_test(NAME cara-zip-rom
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/zip_rom_test.py"
                $<TARGET_FILE:cara-zip-rom-self-test>)
        add_test(NAME cara-save-archive-relocation
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/save_archive_relocation_test.py"
                $<TARGET_FILE:cara-save-archive-relocation-self-test>
                "${CMAKE_CURRENT_BINARY_DIR}/save-archive-relocation-fixtures")
    endif()
    add_executable(cara-vertex-index-range-self-test ../../tests/vertex_index_range_test.cpp)
    target_include_directories(cara-vertex-index-range-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-fastinterp-self-test fastinterp_self_test.cpp)
    target_link_libraries(cara-fastinterp-self-test PRIVATE core common ${PLATFORM_LIBRARIES} Threads::Threads)
endif()

if (CARA_SOFTWARE_PRESENTATION AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_executable(cara-dlp-child-boot-self-test ../../tests/dlp_child_boot_hle.cpp)
    target_link_libraries(cara-dlp-child-boot-self-test PRIVATE core common ${PLATFORM_LIBRARIES} Threads::Threads)
    if (Python3_Interpreter_FOUND)
        add_test(NAME cara-dlp-child-boot
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/dlp_child_boot_test.py"
                $<TARGET_FILE:cara-dlp-child-boot-self-test> "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
    add_executable(cara-arm-tick-self-test arm_tick_self_test.cpp)
    target_include_directories(cara-arm-tick-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-texture-lookup-self-test texture_lookup_self_test.cpp)
    target_include_directories(cara-texture-lookup-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-render-bookkeeping-self-test render_bookkeeping_self_test.cpp)
    target_include_directories(cara-render-bookkeeping-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-surface-remap-layout-self-test ../../tests/surface_remap_layout_test.cpp)
    target_compile_options(cara-surface-remap-layout-self-test PRIVATE -UNDEBUG)
    add_executable(cara-vertex-upload-bank-self-test vertex_upload_bank_self_test.cpp)
    target_include_directories(cara-vertex-upload-bank-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-frame-pacer-self-test frame_pacer_self_test.cpp)
    target_include_directories(cara-frame-pacer-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-guest-gpu-trace-self-test cara/guest_gpu_trace_self_test.cpp)
    target_include_directories(cara-guest-gpu-trace-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-guest-gpu-trace-self-test PRIVATE Threads::Threads)
    add_executable(cara-pica-submission-probe-self-test cara/pica_submission_probe_self_test.cpp)
    target_include_directories(cara-pica-submission-probe-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-p3d-completion-self-test cara/p3d_completion_self_test.cpp)
    target_include_directories(cara-p3d-completion-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-p3d-completion-self-test PRIVATE core common Boost::serialization ${PLATFORM_LIBRARIES} Threads::Threads)
    add_executable(cara-interrupt-relay-policy-self-test interrupt_relay_policy_self_test.cpp)
    target_link_libraries(cara-interrupt-relay-policy-self-test PRIVATE Boost::boost fmt::fmt microprofile)
    add_executable(cara-presentation-guard-self-test cara/presentation_guard_self_test.cpp)
    target_include_directories(cara-presentation-guard-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-cpu-category-self-test cpu_category_self_test.cpp)
    target_include_directories(cara-cpu-category-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-cpu-category-self-test PRIVATE Threads::Threads)
    add_executable(cara-clock-self-test clock_self_test.cpp)
    target_link_libraries(cara-clock-self-test PRIVATE core common ${PLATFORM_LIBRARIES} Threads::Threads)
    add_executable(cara-input-self-test input_self_test.cpp)
    add_executable(cara-audio-buffer-self-test audio_buffer_self_test.cpp)
    add_executable(cara-dsp-status-self-test dsp_status_self_test.cpp audio_core/hle/mixers.cpp)
    target_link_libraries(cara-dsp-status-self-test PRIVATE common ${PLATFORM_LIBRARIES} Threads::Threads)
    # Compile the actual production mixer with patterned uninitialized locals so this
    # regression fails reliably if its whole-status initialization is removed.
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag("-ftrivial-auto-var-init=pattern" CARA_HAS_PATTERN_AUTO_INIT)
    if(CARA_HAS_PATTERN_AUTO_INIT)
        target_compile_options(cara-dsp-status-self-test PRIVATE -ftrivial-auto-var-init=pattern)
    endif()
    add_executable(cara-interval-cache-self-test interval_cache_self_test.cpp)
    target_link_libraries(cara-interval-cache-self-test PRIVATE Boost::boost)
    add_executable(cara-extdata-state-self-test extdata_state_self_test.cpp)
    target_link_libraries(cara-extdata-state-self-test PRIVATE core common ${PLATFORM_LIBRARIES} Threads::Threads)
    add_executable(cara-save-state-self-test save_state_self_test.cpp)
    target_link_libraries(cara-save-state-self-test PRIVATE core common nihstro-headers cryptopp libzstd_static ${PLATFORM_LIBRARIES} Threads::Threads)
    add_executable(cara-core-cache-self-test core_cache_self_test.cpp)
    target_link_libraries(cara-core-cache-self-test PRIVATE core common ${PLATFORM_LIBRARIES} Threads::Threads)
    add_executable(cara-fastinterp-capacity-self-test ../../tests/fastinterp_capacity_test.cpp)
    target_include_directories(cara-fastinterp-capacity-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-fastinterp-secondary-link-self-test ../../tests/fastinterp_secondary_link_test.cpp)
    target_include_directories(cara-fastinterp-secondary-link-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-fastinterp-simd-tags-self-test ../../tests/fastinterp_simd_tags_test.cpp)
    target_include_directories(cara-fastinterp-simd-tags-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-vertex-memory-pressure-self-test ../../tests/vertex_memory_pressure_test.cpp)
    target_include_directories(cara-vertex-memory-pressure-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-vertex-memory-pressure-self-test PRIVATE Threads::Threads)
    add_executable(cara-vertex-upload-order-self-test ../../tests/vertex_upload_order_reuse_test.cpp)
    target_include_directories(cara-vertex-upload-order-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-fastinterp-chain-recency-self-test ../../tests/fastinterp_chain_recency_test.cpp)
    target_include_directories(cara-fastinterp-chain-recency-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(cara-fastinterp-chain-recency-self-test PRIVATE -UNDEBUG)
    add_executable(cara-guest-pc-cpu-self-test ../../tests/guest_pc_cpu_test.cpp)
    target_include_directories(cara-guest-pc-cpu-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(cara-guest-pc-cpu-self-test PRIVATE -UNDEBUG)
    add_executable(cara-vertex-input-usage-self-test vertex_input_usage_self_test.cpp
        video_core/renderer_opengl/gl_shader_decompiler.cpp)
    target_include_directories(cara-vertex-input-usage-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-vertex-input-usage-self-test PRIVATE common nihstro-headers ${PLATFORM_LIBRARIES})
    add_executable(cara-shader-flow-self-test shader_flow_self_test.cpp
        shader_combiner_self_test.cpp video_core/renderer_opengl/gl_shader_decompiler.cpp)
    # Exercise Apple-style vertex decompilation without changing the linked
    # fragment generator's PicaFSConfig layout in the combiner fixture.
    set_property(SOURCE video_core/renderer_opengl/gl_shader_decompiler.cpp APPEND
        PROPERTY COMPILE_DEFINITIONS
        "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,cara-shader-flow-self-test>:CARA_IOS_GLES=1>")
    target_link_libraries(cara-shader-flow-self-test PRIVATE core common glad nihstro-headers ${PLATFORM_LIBRARIES} Threads::Threads)
    if (APPLE)
        target_link_libraries(cara-shader-flow-self-test PRIVATE "-framework OpenGL")
    endif()
    add_executable(cara-raster-self-test raster_self_test.cpp)
    target_link_libraries(cara-raster-self-test PRIVATE core common nihstro-headers ${PLATFORM_LIBRARIES} Threads::Threads)
    add_executable(cara-no-jit-probe no_jit_probe.cpp)
    target_link_libraries(cara-no-jit-probe PRIVATE core common ${PLATFORM_LIBRARIES} Threads::Threads)
endif()

if (APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS" AND NOT CARA_SOFTWARE_PRESENTATION)
    if (CARA_MAC_ATLAS_PIPELINE)
        add_executable(cara-mac-atlas-self-test EXCLUDE_FROM_ALL mac_atlas_self_test.cpp mac_atlas_clip_self_test.cpp
            cara/native_mac/config.cpp ios/gpu_state_self_test.cpp ios/gpu_vertex_self_test.cpp)
        target_compile_options(cara-mac-atlas-self-test PRIVATE -UNDEBUG)
        target_link_libraries(cara-mac-atlas-self-test PRIVATE core common input_common inih glad nihstro-headers SDL2
            ${PLATFORM_LIBRARIES} Threads::Threads "-framework OpenGL")
    endif()
    # Explicit GPU correctness test: unavailable contexts must fail, not skip.
    add_executable(cara-mac-depth-self-test EXCLUDE_FROM_ALL mac_depth_self_test.cpp)
    target_link_libraries(cara-mac-depth-self-test PRIVATE core common glad
        ${PLATFORM_LIBRARIES} Threads::Threads "-framework OpenGL")
    add_executable(cara-host-include-scissor-self-test EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/host_include_scissor_test.cpp")
    target_include_directories(cara-host-include-scissor-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-host-include-scissor-self-test PRIVATE glad)
    target_compile_options(cara-host-include-scissor-self-test PRIVATE -UNDEBUG)

    add_executable(cara-scissor-damage-self-test EXCLUDE_FROM_ALL
        ../../tests/scissor_damage_test.cpp)
    target_include_directories(cara-scissor-damage-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(cara-scissor-damage-self-test PRIVATE -UNDEBUG)
    add_executable(cara-scissor-damage-interval-self-test EXCLUDE_FROM_ALL
        ../../tests/scissor_damage_interval_test.cpp
        video_core/renderer_opengl/gl_surface_params.cpp)
    target_compile_options(cara-scissor-damage-interval-self-test PRIVATE -UNDEBUG)
    target_link_libraries(cara-scissor-damage-interval-self-test PRIVATE core common glad nihstro-headers
        ${PLATFORM_LIBRARIES} Threads::Threads "-framework OpenGL")
    # Avoid loading unused SDL compatibility libraries in this metadata-only tool.
    target_link_options(cara-scissor-damage-interval-self-test PRIVATE -Wl,-dead_strip -Wl,-dead_strip_dylibs)
    add_executable(cara-mac-scissor-damage-self-test EXCLUDE_FROM_ALL mac_scissor_damage_self_test.cpp)
    # Test-only access to the real cache for the ROM-free ownership oracle.
    target_compile_options(cara-mac-scissor-damage-self-test PRIVATE -fno-access-control)
    target_link_libraries(cara-mac-scissor-damage-self-test PRIVATE core common glad nihstro-headers
        ${PLATFORM_LIBRARIES} Threads::Threads "-framework OpenGL")
    add_executable(cara-mac-blit-state-self-test EXCLUDE_FROM_ALL mac_blit_state_self_test.cpp)
    target_link_libraries(cara-mac-blit-state-self-test PRIVATE core common glad nihstro-headers
        ${PLATFORM_LIBRARIES} Threads::Threads "-framework OpenGL")
    add_executable(cara-mac-lut-self-test EXCLUDE_FROM_ALL mac_lut_self_test.cpp)
    target_link_libraries(cara-mac-lut-self-test PRIVATE core common glad nihstro-headers
        ${PLATFORM_LIBRARIES} Threads::Threads "-framework OpenGL")
    # Metadata-only: includes the actual private FindMatch implementation and
    # tests its selected interval without allocating any GL resource/context.
    add_executable(cara-surface-copy-interval-self-test EXCLUDE_FROM_ALL
        ../../tests/surface_copy_interval_property_test.cpp
        video_core/renderer_opengl/gl_surface_params.cpp)
    target_link_libraries(cara-surface-copy-interval-self-test PRIVATE core common glad nihstro-headers
        ${PLATFORM_LIBRARIES} Threads::Threads "-framework OpenGL")
    target_compile_options(cara-surface-copy-interval-self-test PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(cara-surface-copy-interval-self-test PRIVATE -Wl,-dead_strip -Wl,-dead_strip_dylibs)
endif()

if(CARA_INTERNAL_HOST_PC_SAMPLER)
    add_library(cara-host-pc-sampler STATIC cara/host_pc_sampler.cpp)
    target_link_libraries(cara-host-pc-sampler PUBLIC Threads::Threads)
    target_include_directories(cara-host-pc-sampler PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-host-pc-sampler-self-test EXCLUDE_FROM_ALL cara/host_pc_sampler_self_test.cpp)
    target_link_libraries(cara-host-pc-sampler-self-test PRIVATE cara-host-pc-sampler)
endif()

if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJCXX)
    if(CARA_IOS_HARDWARE_RENDERER)
        # Explicit ROM-free GLES production-path oracle; never opens Cara's container.
        add_executable(cara-gles-lut-self-test MACOSX_BUNDLE EXCLUDE_FROM_ALL
            ios/gles_lut_self_test.mm)
        target_compile_options(cara-gles-lut-self-test PRIVATE -fobjc-arc -Wno-deprecated-declarations)
        target_link_libraries(cara-gles-lut-self-test PRIVATE core common glad nihstro-headers
            Threads::Threads ${PLATFORM_LIBRARIES} "-framework UIKit" "-framework Foundation"
            "-framework OpenGLES" "-framework QuartzCore")
        set_target_properties(cara-gles-lut-self-test PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/gles_lut_self_test.plist"
            XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
            XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
    endif()
    file(GLOB CARA_BUNDLED_SKINS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ios/skins/*.deltaskin")
    option(CARA_IOS_PUBLIC_SHARING "Enable Online Rooms and automatic Nearby StreetPass on iOS" OFF)
    add_executable(cara-ios MACOSX_BUNDLE ios/main.mm ios/software_keyboard.mm ios/game_report.mm ios/action_layout.mm ios/library_store.mm ios/artwork_store.mm ios/shell_controllers.mm ios/network_controller.mm ios/input_hub.mm ios/state_catalog.mm ios/feature_controllers.mm ios/configuration_store.mm ios/save_sync.mm ios/skin_layout.mm ios/skin_controls.mm ${CARA_BUNDLED_SKINS})
    set(report_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/cara-reports/public")
    set(report_assets "${report_dir}/index.html" "${report_dir}/form.js" "${report_dir}/form.css")
    target_sources(cara-ios PRIVATE ${report_assets})
    set_source_files_properties(${report_assets} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/Report")
    cara_bundle_sevenzip_licenses(cara-ios)
    set(cara_retail_crypto_notice "${CMAKE_CURRENT_SOURCE_DIR}/../../LICENSES/Project_CTR-MIT.txt")
    target_sources(cara-ios PRIVATE "${cara_retail_crypto_notice}")
    set_source_files_properties("${cara_retail_crypto_notice}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/Licenses")
    set(CARA_OFFLINE_CATALOGS ios/GameEvidence.json ios/Figures/Figures.json ios/Figures/AmiiboAPI-LICENSE.txt)
    target_sources(cara-ios PRIVATE ${CARA_OFFLINE_CATALOGS})
    set_source_files_properties(${CARA_OFFLINE_CATALOGS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_source_files_properties(${CARA_BUNDLED_SKINS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    file(GLOB CARA_MENU_SOUNDS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ios/MenuSounds/*.caf")
    target_sources(cara-ios PRIVATE ${CARA_MENU_SOUNDS} ios/MenuSounds/NOTICE)
    set_source_files_properties(${CARA_MENU_SOUNDS} ios/MenuSounds/NOTICE PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/MenuSounds")
    target_compile_options(cara-ios PRIVATE -fobjc-arc)
    if (CARA_PRIVATE_IOS_METAL_LCD)
        add_dependencies(cara-ios cara-pica-metallib)
        get_target_property(CARA_IOS_PICA_METAL_LIBRARY video_core CARA_PICA_METAL_LIBRARY)
        get_target_property(CARA_IOS_PICA_SCALED_CROP_LIBRARY video_core CARA_PICA_SCALED_CROP_LIBRARY)
        if (NOT CARA_IOS_PICA_METAL_LIBRARY OR NOT CARA_IOS_PICA_SCALED_CROP_LIBRARY)
            message(FATAL_ERROR "The iOS Metal renderer requires both compiled PICA shader libraries")
        endif()
        foreach(pica_library IN ITEMS "${CARA_IOS_PICA_METAL_LIBRARY}" "${CARA_IOS_PICA_SCALED_CROP_LIBRARY}")
            set_property(TARGET cara-ios APPEND PROPERTY LINK_DEPENDS "${pica_library}")
            add_custom_command(TARGET cara-ios POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${pica_library}"
                    "$<TARGET_BUNDLE_DIR:cara-ios>"
                VERBATIM)
        endforeach()
        target_sources(cara-ios PRIVATE ios/metal_lcd_view.mm)
        target_link_libraries(cara-ios PRIVATE video_core "-framework Metal")
    endif()
    if(CARA_INTERNAL_HOST_PC_SAMPLER)
        target_link_libraries(cara-ios PRIVATE cara-host-pc-sampler)
        # ThinLTO backend objects carry optimized line tables needed by dsymutil.
        target_link_options(cara-ios PRIVATE
            "LINKER:-object_path_lto,${CMAKE_CURRENT_BINARY_DIR}/cara-host-pc-lto-objects")
    endif()
    if (CARA_IOS_HARDWARE_RENDERER)
        target_link_libraries(cara-ios PRIVATE "-framework CoreImage")
        target_sources(cara-ios PRIVATE ios/game_movie.mm ios/gpu_vertex_self_test.cpp ios/gpu_depth_self_test.cpp ios/gpu_state_self_test.cpp)
        target_link_libraries(cara-ios PRIVATE nihstro-headers)
        target_link_libraries(cara-ios PRIVATE glad "-framework OpenGLES")
    endif()
    target_sources(cara-ios PRIVATE ios/device_sensors.mm ios/ios_microphone.mm)
    set(CARA_IOS_NETWORK_METADATA "${CARA_IOS_PUBLIC_SHARING}")
    if(CARA_IOS_PRIVATE_DLP)
        target_compile_definitions(cara-ios PRIVATE CARA_PRIVATE_DLP=1)
        target_link_libraries(cara-ios PRIVATE "-framework MultipeerConnectivity")
        if(NOT CARA_IOS_PUBLIC_SHARING)
            set(CARA_IOS_NETWORK_METADATA "DLP_ONLY")
        endif()
    endif()
    if(CARA_IOS_PUBLIC_SHARING)
        target_sources(cara-ios PRIVATE core/frontend/apple/nearby_streetpass.mm)
        target_link_libraries(cara-ios PRIVATE "-framework MultipeerConnectivity")
    else()
        target_compile_definitions(cara-ios PRIVATE CARA_IOS_DISABLE_PUBLIC_SHARING=1)
    endif()
    target_link_libraries(cara-ios PRIVATE core common libzstd_static Threads::Threads
        "-framework Foundation" "-lobjc" "-framework UIKit" "-framework WebKit" "-framework Metal" "-framework CoreGraphics" "-framework UniformTypeIdentifiers" "-framework ImageIO" "-framework QuartzCore" "-framework GameController" "-framework AudioToolbox"
        "-framework CoreNFC" "-framework AVFoundation" "-framework CoreMotion" "-framework CoreMedia" "-framework CoreVideo" z)
    set_target_properties(cara-ios PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist"
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")

    option(CARA_PRIVATE_MOTION "Build experimental GLES-to-Metal 120 Hz presenter" OFF)
    if(CARA_PRIVATE_MOTION)
        if(NOT CARA_IOS_HARDWARE_RENDERER)
            message(FATAL_ERROR "Cara Motion requires the iOS GLES renderer")
        endif()
        target_compile_definitions(cara-ios PRIVATE CARA_PRIVATE_MOTION=1)
        target_compile_definitions(video_core PRIVATE CARA_PRIVATE_MOTION=1)
        # Bundle MSL as text so this experiment needs no optional offline toolchain.
        set(motion_source "${CMAKE_CURRENT_BINARY_DIR}/cara_motion.txt")
        configure_file(ios/cara_motion.metal "${motion_source}" COPYONLY)
        set_source_files_properties("${motion_source}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        target_sources(cara-ios PRIVATE ios/cara_motion.mm "${motion_source}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist")
        file(READ "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist" motion_info)
        string(REPLACE "<plist version=\"1.0\">\n<dict>" "<plist version=\"1.0\">\n<dict>\n    <key>CADisableMinimumFrameDurationOnPhone</key><true/>" motion_info "${motion_info}")
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/Motion-Info.plist" "${motion_info}")
        set_target_properties(cara-ios PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Motion-Info.plist")
    endif()

    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    find_program(CARA_XCRUN xcrun REQUIRED)
    set(CARA_ICON_PLATFORM iphoneos)
    if (CMAKE_OSX_SYSROOT MATCHES "iphonesimulator|iPhoneSimulator")
        set(CARA_ICON_PLATFORM iphonesimulator)
    endif()
    set(CARA_ICON_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cara-icons")
    set(CARA_ICON_INFO "${CMAKE_CURRENT_BINARY_DIR}/cara-icon-info.plist")
    set(CARA_ICON_STAMP "${CMAKE_CURRENT_BINARY_DIR}/cara-icons.stamp")
    file(GLOB_RECURSE CARA_ICON_INPUTS CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/ios/Assets.xcassets/*")
    add_custom_command(OUTPUT "${CARA_ICON_STAMP}" "${CARA_ICON_INFO}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CARA_ICON_OUTPUT}"
        COMMAND "${CARA_XCRUN}" actool
            --compile "${CARA_ICON_OUTPUT}"
            --platform "${CARA_ICON_PLATFORM}"
            --minimum-deployment-target 15.0
            --app-icon AppIcon --target-device iphone --target-device ipad
            --alternate-app-icon AppIconSilver --alternate-app-icon AppIconAmber
            --alternate-app-icon AppIconLime --alternate-app-icon AppIconOnyx
            --output-partial-info-plist "${CARA_ICON_INFO}"
            --output-format human-readable-text
            "${CMAKE_CURRENT_SOURCE_DIR}/ios/Assets.xcassets"
        COMMAND ${CMAKE_COMMAND} -E touch "${CARA_ICON_STAMP}"
        DEPENDS ${CARA_ICON_INPUTS}
        VERBATIM)
    add_custom_target(cara-ios-icons DEPENDS "${CARA_ICON_STAMP}")
    add_dependencies(cara-ios cara-ios-icons)
    set(CARA_IOS_PRIVACY_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/ios/PrivacyInfo.xcprivacy")
    set_property(TARGET cara-ios APPEND PROPERTY LINK_DEPENDS
        "${CARA_ICON_STAMP}" "${CARA_IOS_PRIVACY_MANIFEST}"
        "${CMAKE_SOURCE_DIR}/../tools/merge_icon_plist.py")
    add_custom_command(TARGET cara-ios POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CARA_IOS_PRIVACY_MANIFEST}" "$<TARGET_BUNDLE_DIR:cara-ios>/PrivacyInfo.xcprivacy"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CARA_ICON_OUTPUT}" "$<TARGET_BUNDLE_DIR:cara-ios>"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/../tools/merge_icon_plist.py"
            "$<TARGET_BUNDLE_DIR:cara-ios>/Info.plist" "${CARA_ICON_INFO}" "${CARA_ICON_PLATFORM}" "${CARA_IOS_NETWORK_METADATA}"
        VERBATIM)
endif()

# Gradle also selects EXCLUDE_FROM_ALL executables, so Android must opt in.
option(CARA_ANDROID_STATE_TEST "Build the standalone Android counter test" OFF)
if((ANDROID AND CARA_ANDROID_STATE_TEST) OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(counter_sources save_state_self_test.cpp video_core/video_core.cpp
        video_core/renderer_software.cpp)
    if(ANDROID)
        add_executable(cara-mobile-state-test EXCLUDE_FROM_ALL ${counter_sources})
        target_link_libraries(cara-mobile-state-test PRIVATE android EGL log)
    else()
        set(counter_elf "${CMAKE_CURRENT_BINARY_DIR}/counter.elf")
        add_custom_command(OUTPUT "${counter_elf}"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/../tools/make_test_elf.py" "${counter_elf}"
            DEPENDS "${CMAKE_SOURCE_DIR}/../tools/make_test_elf.py" VERBATIM)
        set_source_files_properties("${counter_elf}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        add_executable(cara-mobile-state-test MACOSX_BUNDLE EXCLUDE_FROM_ALL
            ${counter_sources} ios/mobile_state_test.mm "${counter_elf}")
        target_compile_definitions(cara-mobile-state-test PRIVATE CARA_MOBILE_TEST_IOS=1)
        target_compile_options(cara-mobile-state-test PRIVATE "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
        target_link_libraries(cara-mobile-state-test PRIVATE "-framework Foundation"
            "-framework UIKit" "-framework OpenGLES" "-framework QuartzCore"
            "-framework AVFoundation" "-framework AudioToolbox" z)
        set_target_properties(cara-mobile-state-test PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/mobile_state_test.plist"
            XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2")
    endif()
    target_compile_definitions(cara-mobile-state-test PRIVATE CARA_SOFTWARE_PRESENTATION=1)
    target_include_directories(cara-mobile-state-test PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(cara-mobile-state-test PRIVATE common core network video_core glad
        nihstro-headers cryptopp libzstd_static Threads::Threads ${PLATFORM_LIBRARIES})
endif()

if (APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_language(OBJCXX)
    add_executable(cara-save-sync-self-test ios/save_sync_self_test.mm ios/save_sync.mm)
    target_compile_options(cara-save-sync-self-test PRIVATE -fobjc-arc -Wno-deprecated-declarations)
    target_include_directories(cara-save-sync-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-save-sync-self-test PRIVATE "-framework Foundation")
    add_executable(cara-play-profile-self-test ios/play_profile_self_test.cpp)
    target_include_directories(cara-play-profile-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(cara-input-hub-self-test ios/input_hub_self_test.mm ios/input_hub.mm)
    target_compile_options(cara-input-hub-self-test PRIVATE -fobjc-arc)
    target_include_directories(cara-input-hub-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-input-hub-self-test PRIVATE "-framework Foundation" "-framework GameController" "-framework CoreGraphics")
    add_executable(cara-state-catalog-self-test ios/state_catalog_self_test.mm ios/state_catalog.mm ios/save_sync.mm)
    target_compile_options(cara-state-catalog-self-test PRIVATE -fobjc-arc -Wno-deprecated-declarations)
    target_include_directories(cara-state-catalog-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-state-catalog-self-test PRIVATE "-framework Foundation")
    add_executable(cara-configuration-self-test ios/configuration_store_self_test.mm ios/configuration_store.mm ios/save_sync.mm ios/skin_layout.mm)
    target_compile_options(cara-configuration-self-test PRIVATE -fobjc-arc -Wno-deprecated-declarations)
    target_include_directories(cara-configuration-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-configuration-self-test PRIVATE "-framework Foundation" "-framework CoreGraphics" z)
    add_executable(cara-library-self-test ios/library_store_self_test.mm ios/library_store.mm)
    target_compile_options(cara-library-self-test PRIVATE -fobjc-arc)
    target_include_directories(cara-library-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(cara-library-self-test PRIVATE "-framework Foundation")
    add_executable(cara-skin-self-test ios/skin_self_test.mm ios/skin_layout.mm)
    target_compile_options(cara-skin-self-test PRIVATE -fobjc-arc)
    target_include_directories(cara-skin-self-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(cara-skin-self-test PRIVATE CARA_BUILTIN_SKIN="${CMAKE_CURRENT_SOURCE_DIR}/ios/skins/CarbonDuo.deltaskin")
    target_link_libraries(cara-skin-self-test PRIVATE "-framework Foundation" "-framework CoreGraphics" z)
endif()

# Pure generated-source rewrite checks: no driver, ROM or guest execution.
add_executable(cara-shader-suffix-sharing-self-test
    "${PROJECT_SOURCE_DIR}/../tests/shader_suffix_sharing_test.cpp")
target_include_directories(cara-shader-suffix-sharing-self-test PRIVATE
    "${PROJECT_SOURCE_DIR}/src/video_core/renderer_opengl")
target_compile_options(cara-shader-suffix-sharing-self-test PRIVATE
    "$<$<CXX_COMPILER_ID:Clang,AppleClang,GNU>:-UNDEBUG>")

if (UNIX AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_executable(cara-gl-host-latency-reader EXCLUDE_FROM_ALL
        "${PROJECT_SOURCE_DIR}/../tools/read_gl_host_latency.cpp")
    target_include_directories(cara-gl-host-latency-reader PRIVATE "${PROJECT_SOURCE_DIR}/src")
endif()

if (UNIX AND NOT CARA_MAC_ATLAS_PIPELINE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_executable(cara-gl-observer-stub-self-test EXCLUDE_FROM_ALL
        "${PROJECT_SOURCE_DIR}/../tests/gl_observer_stub_test.cpp"
        video_core/renderer_opengl/gl_observer_stubs.cpp)
    target_include_directories(cara-gl-observer-stub-self-test PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_compile_options(cara-gl-observer-stub-self-test PRIVATE -UNDEBUG)
endif()
