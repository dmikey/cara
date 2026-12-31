# Modified for Cara on 2026-11-12; see NOTICE for attribution.
# CMake 3.8 required for 17 to be a valid value for CXX_STANDARD
cmake_minimum_required(VERSION 3.8)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/CMakeModules")
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/externals/cmake-modules")
include(DownloadExternals)
include(CMakeDependentOption)

project(cara)

if (APPLE OR ANDROID)
    # Boost 1.70 uses the C++14 function base classes removed from newer libc++.
    add_definitions(-D_LIBCPP_ENABLE_CXX17_REMOVED_UNARY_BINARY_FUNCTION)
endif()

# Build-time optimization only; no runtime executable memory generation.
set(CARA_CPU_TARGET "generic" CACHE STRING "Host CPU target: generic or apple-m4")
set_property(CACHE CARA_CPU_TARGET PROPERTY STRINGS generic apple-m4)
option(CARA_INTERNAL_HOST_PC_SAMPLER "Build internal Apple ARM64 host PC diagnostics" OFF)
if(CARA_INTERNAL_HOST_PC_SAMPLER)
    if(NOT APPLE)
        message(FATAL_ERROR "Host PC diagnostics require Apple ARM64")
    endif()
    add_definitions(-DCARA_INTERNAL_HOST_PC_SAMPLER=1)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-gline-tables-only>")
endif()
option(CARA_ENABLE_LTO "Enable link-time optimization" OFF)
option(CARA_PGO_GENERATE "Instrument a private gameplay training build" OFF)
set(CARA_PGO_USE "" CACHE FILEPATH "Merged LLVM gameplay profile")
if(NOT CARA_CPU_TARGET STREQUAL "generic")
    if(NOT CARA_CPU_TARGET STREQUAL "apple-m4" OR NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        message(FATAL_ERROR "apple-m4 requires a physical M4 iOS device build")
    endif()
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX,OBJCXX>:-mcpu=apple-m4>")
endif()
if(CARA_ENABLE_LTO)
    cmake_policy(SET CMP0069 NEW)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT cara_ipo_ok OUTPUT cara_ipo_error LANGUAGES C CXX)
    if(NOT cara_ipo_ok)
        message(FATAL_ERROR "LTO unavailable: ${cara_ipo_error}")
    endif()
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()
if(CARA_PGO_GENERATE AND CARA_PGO_USE)
    message(FATAL_ERROR "Choose PGO generation or use, not both")
endif()
if(CARA_PGO_GENERATE)
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX,OBJCXX>:-fprofile-generate>")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -fprofile-generate")
    add_definitions(-DCARA_PGO_GENERATE=1)
elseif(CARA_PGO_USE)
    if(NOT EXISTS "${CARA_PGO_USE}")
        message(FATAL_ERROR "The supplied PGO profile does not exist")
    endif()
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX,OBJCXX>:-fprofile-use=${CARA_PGO_USE}>")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -fprofile-use=\"${CARA_PGO_USE}\"")
endif()

option(CARA_INTERPRETER_GUEST_DEBUG "Enable guest GDB checks inside the CPU interpreter" ON)
if (NOT CARA_INTERPRETER_GUEST_DEBUG)
    add_definitions(-DCARA_NO_GUEST_DEBUGGER=1)
endif()

option(CARA_IOS_HARDWARE_RENDERER "Native iOS GLES3 graphics" ON)
if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_definitions(-DCARA_IOS=1)
    if (CARA_IOS_HARDWARE_RENDERER)
        add_definitions(-DCARA_IOS_GLES=1)
    endif()
endif()
option(CARA_ANDROID_ORDERED_GLES "Build the Android driver-thread experiment" OFF)
if(CARA_ANDROID_ORDERED_GLES)
    if(NOT ANDROID)
        message(FATAL_ERROR "CARA_ANDROID_ORDERED_GLES requires Android")
    endif()
    add_compile_definitions(CARA_GL_CONTEXT_DISPATCH=1)
endif()
option(CARA_ANDROID_GLES_ATLAS "Use Cara's GLES atlas renderer on Android" OFF)
if (CARA_ANDROID_GLES_ATLAS)
    if (NOT ANDROID)
        message(FATAL_ERROR "CARA_ANDROID_GLES_ATLAS requires Android")
    endif()
    add_definitions(-DCARA_IOS_GLES=1 -DCARA_ANDROID_GLES_ATLAS=1)
endif()
option(CARA_SOFTWARE_PRESENTATION "Present CPU-rendered LCDs without OpenGL" OFF)
if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
    if (CARA_IOS_HARDWARE_RENDERER)
        set(CARA_SOFTWARE_PRESENTATION OFF CACHE BOOL "Present CPU-rendered LCDs without OpenGL" FORCE)
    else()
        set(CARA_SOFTWARE_PRESENTATION ON CACHE BOOL "Present CPU-rendered LCDs without OpenGL" FORCE)
    endif()
endif()
if (CARA_SOFTWARE_PRESENTATION)
    add_definitions(-DCARA_SOFTWARE_PRESENTATION=1)
endif()

# Developer-only reuse of the atlas vertex path through a real native GL4.1 context.
# This alias changes shared layouts, so it must apply to every translation unit.
option(CARA_MAC_ATLAS_PIPELINE "Prototype atlas vertex pipeline on native macOS OpenGL4.1" OFF)
if (CARA_MAC_ATLAS_PIPELINE)
    if (NOT APPLE OR ANDROID OR CMAKE_SYSTEM_NAME STREQUAL "iOS" OR NOT CARA_MAC_SDL_DEV_HOST)
        message(FATAL_ERROR "Mac atlas prototype requires native Apple CARA_MAC_SDL_DEV_HOST")
    endif()
    if (CARA_SOFTWARE_PRESENTATION)
        message(FATAL_ERROR "Mac atlas prototype requires hardware presentation")
    endif()
    add_definitions(-DCARA_MAC_ATLAS_PIPELINE=1 -DCARA_IOS_GLES=1)
endif()

# Private storage-density prototype; src configures a shared layout header.
option(CARA_FASTINTERP_RELATIVE_DISPATCH "Experiment with Apple ARM64 handler offsets" OFF)
option(CARA_FASTINTERP_COMPACT_DECODED "Prototype 16-byte interpreter decoded records" OFF)

option(CARA_MAC_CPU_JIT "Build the optional prepared Dynarmic CPU backend for native arm64 Mac" OFF)
if(CARA_MAC_CPU_JIT)
    if(NOT APPLE OR CMAKE_SYSTEM_NAME STREQUAL "iOS" OR NOT CARA_MAC_SDL_DEV_HOST OR NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
        message(FATAL_ERROR "Mac CPU JIT requires the native arm64 Mac frontend")
    endif()
    add_definitions(-DCARA_MAC_CPU_JIT=1)
endif()
option(CARA_ANDROID_CPU_JIT "Build the prepared Dynarmic CPU backend for Android ARM64" OFF)
if(CARA_ANDROID_CPU_JIT)
    if(NOT ANDROID OR NOT ANDROID_ABI STREQUAL "arm64-v8a")
        message(FATAL_ERROR "Android CPU JIT requires the Android arm64-v8a frontend")
    endif()
    add_definitions(-DCARA_ANDROID_CPU_JIT=1)
endif()

if(CARA_MAC_CPU_JIT OR CARA_ANDROID_CPU_JIT)
    set(CARA_NATIVE_CPU_JIT ON)
    add_definitions(-DCARA_NATIVE_CPU_JIT=1)
endif()

option(CARA_ENABLE_JIT "Build CPU and host shader JIT backends" OFF)
if(CARA_NATIVE_CPU_JIT AND CARA_ENABLE_JIT)
    message(FATAL_ERROR "Native CPU-only JIT requires the global CPU/shader JIT flag OFF")
endif()
if (CARA_MAC_ATLAS_PIPELINE AND CARA_ENABLE_JIT)
    message(FATAL_ERROR "Mac atlas prototype requires CARA_ENABLE_JIT=OFF")
endif()
if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(CARA_ENABLE_JIT OFF CACHE BOOL "Build CPU and host shader JIT backends" FORCE)
endif()
if (CARA_ENABLE_JIT)
    add_definitions(-DCARA_ENABLE_JIT=1)
endif()

# Set bundled sdl2/qt as dependent options.
# OFF by default, but if ENABLE_SDL2 and MSVC are true then ON
option(ENABLE_SDL2 "Enable the SDL2 frontend" OFF)
CMAKE_DEPENDENT_OPTION(CARA_USE_BUNDLED_SDL2 "Download bundled SDL2 binaries" ON "ENABLE_SDL2;MSVC" OFF)

option(ENABLE_QT "Enable the Qt frontend" OFF)
option(ENABLE_QT_TRANSLATION "Enable translations for the Qt frontend" OFF)
CMAKE_DEPENDENT_OPTION(CARA_USE_BUNDLED_QT "Download bundled Qt binaries" ON "ENABLE_QT;MSVC" OFF)

option(ENABLE_WEB_SERVICE "Enable web services (telemetry, etc.)" OFF)

option(ENABLE_CUBEB "Enables the cubeb audio backend" OFF)

option(ENABLE_FFMPEG_AUDIO_DECODER "Enable FFmpeg audio (AAC) decoder" OFF)
option(ENABLE_FFMPEG_VIDEO_DUMPER "Enable FFmpeg video dumper" OFF)

if (ENABLE_FFMPEG_AUDIO_DECODER OR ENABLE_FFMPEG_VIDEO_DUMPER)
    set(ENABLE_FFMPEG ON)
endif()

CMAKE_DEPENDENT_OPTION(CARA_USE_BUNDLED_FFMPEG "Download bundled FFmpeg binaries" ON "ENABLE_FFMPEG;MSVC" OFF)

option(USE_DISCORD_PRESENCE "Enables Discord Rich Presence" OFF)

CMAKE_DEPENDENT_OPTION(ENABLE_MF "Use Media Foundation decoder (preferred over FFmpeg)" ON "WIN32" OFF)

CMAKE_DEPENDENT_OPTION(COMPILE_WITH_DWARF "Add DWARF debugging information" ON "MINGW" OFF)



# Detect current compilation architecture and create standard definitions
# =======================================================================

include(CheckAndAddFlag)
check_and_add_flag(VISIBILITY_INLINES_HIDDEN -fvisibility-inlines-hidden)
check_and_add_flag(VISIBILITY_HIDDEN -fvisibility=hidden)

if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    set(_M_ARM 1)
    set(_M_ARM64 1)
    add_definitions(-D_M_ARM=1)
    add_definitions(-D_M_ARM64=1)
    # CRC instruction set is used in the CRC32 hash function
    check_and_add_flag(HAVE_ARCH_ARMV8 -march=armv8-a+crc)
endif()

include(CheckSymbolExists)
function(detect_architecture symbol arch)
    if (NOT DEFINED ARCHITECTURE)
        set(CMAKE_REQUIRED_QUIET 1)
        check_symbol_exists("${symbol}" "" ARCHITECTURE_${arch})
        unset(CMAKE_REQUIRED_QUIET)

        # The output variable needs to be unique across invocations otherwise
        # CMake's crazy scope rules will keep it defined
        if (ARCHITECTURE_${arch})
            set(ARCHITECTURE "${arch}" PARENT_SCOPE)
            set(ARCHITECTURE_${arch} 1 PARENT_SCOPE)
            add_definitions(-DARCHITECTURE_${arch}=1)
        endif()
    endif()
endfunction()

if (NOT ENABLE_GENERIC)
    if (MSVC)
        detect_architecture("_M_AMD64" x86_64)
        detect_architecture("_M_IX86" x86)
        detect_architecture("_M_ARM" ARM)
        detect_architecture("_M_ARM64" ARM64)
    else()
        detect_architecture("__x86_64__" x86_64)
        detect_architecture("__i386__" x86)
        detect_architecture("__arm__" ARM)
        detect_architecture("__aarch64__" ARM64)
    endif()
endif()
if (NOT DEFINED ARCHITECTURE)
    set(ARCHITECTURE "GENERIC")
    set(ARCHITECTURE_GENERIC 1)
    add_definitions(-DARCHITECTURE_GENERIC=1)
endif()
message(STATUS "Target architecture: ${ARCHITECTURE}")


# Configure C++ standard
# ===========================

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# set up output paths for executable binaries
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)


# System imported libraries
# ======================

find_package(Boost 1.66.0 QUIET)
if (NOT Boost_FOUND)
    message(STATUS "Boost 1.66.0 or newer not found, falling back to externals")

    set(BOOST_ROOT "${PROJECT_SOURCE_DIR}/externals/boost")
    set(Boost_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/externals/boost")
    set(Boost_NO_SYSTEM_PATHS OFF)
    find_package(Boost QUIET REQUIRED)
endif()

# Prefer the -pthread flag on Linux.
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

if (ENABLE_SDL2)
    if (CARA_USE_BUNDLED_SDL2)
        # Detect toolchain and platform
        if ((MSVC_VERSION GREATER_EQUAL 1910 AND MSVC_VERSION LESS 1930) AND ARCHITECTURE_x86_64)
            set(SDL2_VER "SDL2-2.0.8")
        else()
            message(FATAL_ERROR "No bundled SDL2 binaries for your toolchain. Disable CARA_USE_BUNDLED_SDL2 and provide your own.")
        endif()

        if (DEFINED SDL2_VER)
            download_bundled_external("sdl2/" ${SDL2_VER} SDL2_PREFIX)
        endif()

        set(SDL2_FOUND YES)
        set(SDL2_INCLUDE_DIR "${SDL2_PREFIX}/include" CACHE PATH "Path to SDL2 headers")
        set(SDL2_LIBRARY "${SDL2_PREFIX}/lib/x64/SDL2.lib" CACHE PATH "Path to SDL2 library")
        set(SDL2_DLL_DIR "${SDL2_PREFIX}/lib/x64/" CACHE PATH "Path to SDL2.dll")
    else()
        find_package(SDL2 REQUIRED)
    endif()

    if (SDL2_FOUND)
        # TODO(yuriks): Make FindSDL2.cmake export an IMPORTED library instead
        add_library(SDL2 INTERFACE)
        target_link_libraries(SDL2 INTERFACE "${SDL2_LIBRARY}")
        target_include_directories(SDL2 INTERFACE "${SDL2_INCLUDE_DIR}")
    endif()
else()
    set(SDL2_FOUND NO)
endif()

if (ENABLE_QT)
    if (CARA_USE_BUNDLED_QT)
        if ((MSVC_VERSION GREATER_EQUAL 1910 AND MSVC_VERSION LESS 1930) AND ARCHITECTURE_x86_64)
            set(QT_VER qt-5.10.0-msvc2017_64)
        else()
            message(FATAL_ERROR "No bundled Qt binaries for your toolchain. Disable CARA_USE_BUNDLED_QT and provide your own.")
        endif()

        if (DEFINED QT_VER)
            download_bundled_external("qt/" ${QT_VER} QT_PREFIX)
        endif()

        set(QT_PREFIX_HINT HINTS "${QT_PREFIX}")
    else()
        # Passing an empty HINTS seems to cause default system paths to get ignored in CMake 2.8 so
        # make sure to not pass anything if we don't have one.
        set(QT_PREFIX_HINT)
    endif()

    find_package(Qt5 REQUIRED COMPONENTS Widgets OpenGL Multimedia ${QT_PREFIX_HINT})

    if (ENABLE_QT_TRANSLATION)
        find_package(Qt5 REQUIRED COMPONENTS LinguistTools ${QT_PREFIX_HINT})
    endif()
endif()

if (ENABLE_FFMPEG)
    if (CARA_USE_BUNDLED_FFMPEG)
        if ((MSVC_VERSION GREATER_EQUAL 1910 AND MSVC_VERSION LESS 1930) AND ARCHITECTURE_x86_64)
            set(FFmpeg_VER "ffmpeg-4.1-win64")
        else()
            message(FATAL_ERROR "No bundled FFmpeg binaries for your toolchain. Disable CARA_USE_BUNDLED_FFMPEG and provide your own.")
        endif()

        if (DEFINED FFmpeg_VER)
            download_bundled_external("ffmpeg/" ${FFmpeg_VER} FFmpeg_PREFIX)
            set(FFMPEG_DIR "${FFmpeg_PREFIX}")
        endif()
    endif()

    find_package(FFmpeg REQUIRED COMPONENTS avcodec avformat avutil swscale swresample)
    if ("${FFmpeg_avcodec_VERSION}" VERSION_LESS "57.48.101")
        message(FATAL_ERROR "Found version for libavcodec is too low. The required version is at least 57.48.101 (included in FFmpeg 3.1 and later).")
    endif()
endif()

if (ENABLE_FFMPEG_VIDEO_DUMPER)
    add_definitions(-DENABLE_FFMPEG_VIDEO_DUMPER)
endif()

# Platform-specific library requirements
# ======================================

if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(PLATFORM_LIBRARIES "-framework Foundation")
elseif (APPLE)
    # Umbrella framework for everything GUI-related
    find_library(COCOA_LIBRARY Cocoa)
    set(PLATFORM_LIBRARIES ${COCOA_LIBRARY} ${IOKIT_LIBRARY} ${COREVIDEO_LIBRARY})
elseif (WIN32)
    # WSAPoll and SHGetKnownFolderPath (AppData/Roaming) didn't exist before WinNT 6.x (Vista)
    add_definitions(-D_WIN32_WINNT=0x0600 -DWINVER=0x0600)
    set(PLATFORM_LIBRARIES winmm ws2_32)
    if (MINGW)
        # PSAPI is the Process Status API
        set(PLATFORM_LIBRARIES ${PLATFORM_LIBRARIES} psapi imm32 version)
    endif()
elseif (CMAKE_SYSTEM_NAME MATCHES "^(Linux|kFreeBSD|GNU|SunOS)$")
    set(PLATFORM_LIBRARIES rt)
endif()

# Setup a custom clang-format target (if clang-format can be found) that will run
# against all the src files. This should be used before making a pull request.
# =======================================================================

set(CLANG_FORMAT_POSTFIX "-6.0")
find_program(CLANG_FORMAT
    NAMES clang-format${CLANG_FORMAT_POSTFIX}
          clang-format
    PATHS ${PROJECT_BINARY_DIR}/externals)
# if find_program doesn't find it, try to download from externals
if (NOT CLANG_FORMAT)
    if (WIN32)
        message(STATUS "Clang format not found! Downloading...")
        set(CLANG_FORMAT "${PROJECT_BINARY_DIR}/externals/clang-format${CLANG_FORMAT_POSTFIX}.exe")
        file(DOWNLOAD
            https://github.com/yuzu-emu/ext-windows-bin/raw/master/clang-format${CLANG_FORMAT_POSTFIX}.exe
            "${CLANG_FORMAT}" SHOW_PROGRESS
            STATUS DOWNLOAD_SUCCESS)
        if (NOT DOWNLOAD_SUCCESS EQUAL 0)
            message(WARNING "Could not download clang format! Disabling the clang format target")
            file(REMOVE ${CLANG_FORMAT})
            unset(CLANG_FORMAT)
        endif()
    else()
        message(WARNING "Clang format not found! Disabling the clang format target")
    endif()
endif()

if (CLANG_FORMAT)
    set(SRCS ${PROJECT_SOURCE_DIR}/src)
    set(CCOMMENT "Running clang format against all the .h and .cpp files in src/")
    if (WIN32)
        add_custom_target(clang-format
            COMMAND powershell.exe -Command "Get-ChildItem '${SRCS}/*' -Include *.cpp,*.h -Recurse | Foreach {&'${CLANG_FORMAT}' -i $_.fullname}"
            COMMENT ${CCOMMENT})
    elseif(MINGW)
        add_custom_target(clang-format
            COMMAND find `cygpath -u ${SRCS}` -iname *.h -o -iname *.cpp | xargs `cygpath -u ${CLANG_FORMAT}` -i
            COMMENT ${CCOMMENT})
    else()
        add_custom_target(clang-format
            COMMAND find ${SRCS} -iname *.h -o -iname *.cpp | xargs ${CLANG_FORMAT} -i
            COMMENT ${CCOMMENT})
    endif()
    unset(SRCS)
    unset(CCOMMENT)
endif()

# Include source code
# ===================

# This function should be passed a list of all files in a target. It will automatically generate
# file groups following the directory hierarchy, so that the layout of the files in IDEs matches the
# one in the filesystem.
function(create_target_directory_groups target_name)
    # Place any files that aren't in the source list in a separate group so that they don't get in
    # the way.
    source_group("Other Files" REGULAR_EXPRESSION ".")

    get_target_property(target_sources "${target_name}" SOURCES)

    foreach(file_name IN LISTS target_sources)
        get_filename_component(dir_name "${file_name}" PATH)
        # Group names use '\' as a separator even though the entire rest of CMake uses '/'...
        string(REPLACE "/" "\\" group_name "${dir_name}")
        source_group("${group_name}" FILES "${file_name}")
    endforeach()
endfunction()

# Gets a UTC timstamp and sets the provided variable to it
function(get_timestamp _var)
    string(TIMESTAMP timestamp UTC)
    set(${_var} "${timestamp}" PARENT_SCOPE)
endfunction()

# Prevent boost from linking against libs when building
add_definitions(-DBOOST_ERROR_CODE_HEADER_ONLY
    -DBOOST_SYSTEM_NO_LIB
    -DBOOST_DATE_TIME_NO_LIB
    -DBOOST_REGEX_NO_LIB
)

# generate git/build information
include(GetGitRevisionDescription)
get_git_head_revision(GIT_REF_SPEC GIT_REV)
git_describe(GIT_DESC --always --long --dirty)
git_branch_name(GIT_BRANCH)
get_timestamp(BUILD_DATE)

if(NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    enable_testing()
    add_subdirectory(dist/installer)
endif()
add_subdirectory(externals)
add_subdirectory(src)


# Set cara-qt project or cara project as default StartUp Project in Visual Studio depending on whether QT is enabled or not
if(ENABLE_QT)
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT cara-qt)
else()
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT cara)
endif()

# Installation instructions
# =========================

# Install freedesktop.org metadata files, following those specifications:
# http://standards.freedesktop.org/desktop-entry-spec/desktop-entry-spec-latest.html
# http://standards.freedesktop.org/icon-theme-spec/icon-theme-spec-latest.html
# http://standards.freedesktop.org/shared-mime-info-spec/shared-mime-info-spec-latest.html
if(ENABLE_QT AND UNIX AND NOT APPLE)
    install(FILES "${PROJECT_SOURCE_DIR}/dist/cara.desktop"
            DESTINATION "${CMAKE_INSTALL_PREFIX}/share/applications")
    install(FILES "${PROJECT_SOURCE_DIR}/dist/cara.svg"
            DESTINATION "${CMAKE_INSTALL_PREFIX}/share/icons/hicolor/scalable/apps")
    install(FILES "${PROJECT_SOURCE_DIR}/dist/cara.xml"
            DESTINATION "${CMAKE_INSTALL_PREFIX}/share/mime/packages")
endif()

if(UNIX)
    if(ENABLE_SDL2)
        install(FILES "${PROJECT_SOURCE_DIR}/dist/cara.6"
                DESTINATION "${CMAKE_INSTALL_PREFIX}/share/man/man6")
    endif()

    if (ENABLE_QT)
        install(FILES "${PROJECT_SOURCE_DIR}/dist/cara-qt.6"
                DESTINATION "${CMAKE_INSTALL_PREFIX}/share/man/man6")
    endif()
endif()
