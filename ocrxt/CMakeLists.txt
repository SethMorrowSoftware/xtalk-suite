cmake_minimum_required(VERSION 3.22)
project(ocrxt LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# ocrxt - text recognition (OCR) with Tesseract, for OpenXTalk (OXT) and the
# xTalk family, also compatible with LiveCode 9.6.3+. This builds zlib,
# libpng, libjpeg-turbo, Leptonica and Tesseract from source at pinned
# commits, and then the C++ shim (src/ocr_shim.cpp) over them into ONE
# loadable library named "ocrxt", with all five linked in statically.
# duckdbxt/CMakeLists.txt and mssqlxt's are this file's ancestors.
#
# Language data is NOT built in: a stack downloads the .traineddata files
# it needs (docs/getting-started.md).
# ---------------------------------------------------------------------------

option(OCRXT_BUILD_TESTS "Build the ocrxt runtime smoke test" OFF)
set(OCRXT_SANITIZE "" CACHE STRING "Sanitizer: '' or 'address' (ASan + UBSan, gcc or clang), the shim and tests only")
set(OCRXT_DEPS "" CACHE PATH
    "A finished prefix of the pinned libraries (another build folder's ocr-deps): skips building them again")

if(EMSCRIPTEN)
    # The web engine links a member's archive into its own module, and
    # Tesseract's would add some ten megabytes and a model download to every
    # web stack; tesseract.js is the browser's own route. Not done here;
    # docs/building.md says what a web build would need.
    message(FATAL_ERROR "ocrxt has no web build yet (docs/building.md)")
endif()

# ---------------------------------------------------------------------------
# The five, each pinned to the COMMIT its release tag names (a tag can be
# moved; a commit id cannot). Bump one, then rebuild every platform (suite
# rule 5), run the tests and read THIRD-PARTY-LICENSES.md against the new
# tree. tools/check-pins.py holds the docs to these lines.
#
#   Tesseract       5.5.5    Apache-2.0      Google and the Tesseract authors
#   Leptonica       1.87.0   BSD-2-Clause    Dan Bloomberg
#   libjpeg-turbo   3.1.4.1  IJG + BSD-3     the libjpeg-turbo project, IJG
#   libpng          1.6.59   libpng-2.0      the PNG Reference Library authors
#   zlib            1.4      zlib            Jean-loup Gailly, Mark Adler
#   cpu_features    0.11.0   Apache-2.0      Google (Android only, below)
#
# WHY THEIR OWN CMAKES RUN, IN ORDER, AS SEPARATE BUILDS. Each finds the one
# before it through find_package, and each names its static library
# differently on every platform (libz.a, zs.lib, libpng16_static.lib,
# tesseract55.lib, ...). So each is built by ExternalProject and INSTALLED
# into one prefix, ocr-deps/, and the shim is a second CMake project
# (src/CMakeLists.txt) configured against that prefix, finding Tesseract
# (and through its package Leptonica and the image libraries) the way their
# own CMake says. They are ALWAYS built optimised: the sanitizer lane
# sanitizes the shim, not them.
#
# Leptonica reads PNG, JPEG, BMP and PNM and writes the pictures of a PDF;
# TIFF, GIF, WebP and JPEG 2000 are left out. libjpeg-turbo is built
# without its SIMD code (it needs the NASM assembler on x86). Tesseract is
# built with only its LSTM recognizer (the legacy engine off, which is what
# the "fast" and "best" language data need), without OpenMP, curl,
# libarchive or its training tools; its own SIMD code is chosen at run time.
# -DFETCHCONTENT_SOURCE_DIR_<NAME>=<checkout> builds from a local copy.
# ---------------------------------------------------------------------------
set(OCRXT_ZLIB_COMMIT      "99623ef7097352da7993ba614161fd6a311e046e")  # v1.4
set(OCRXT_LIBPNG_COMMIT    "cd952f49f95bb27154ae77dbb103032d95f6e580")  # v1.6.59
set(OCRXT_LIBJPEG_COMMIT   "9217719d3a58633923b096af4c1d50d304768a64")  # 3.1.4.1
set(OCRXT_LEPTONICA_COMMIT "13275a278eb55b5746e33f95fbf5a2c8f604b3ab")  # 1.87.0
set(OCRXT_TESSERACT_COMMIT "4292f6890aa86ef64eba32090358f40f69dd6d28")  # 5.5.5
# On Android alone, Tesseract's CMake REQUIRES Google's cpu_features
# (find_package(CpuFeaturesNdkCompat)) and links its ndk_compat library,
# so it is a sixth stage there and nowhere else.
set(OCRXT_CPU_FEATURES_COMMIT "81d13c49649f0714dd41fb56bb246398b6584085")  # v0.11.0

include(FetchContent)
FetchContent_Declare(zlib
    GIT_REPOSITORY https://github.com/madler/zlib.git
    GIT_TAG        ${OCRXT_ZLIB_COMMIT}
    GIT_SHALLOW    FALSE
    SOURCE_SUBDIR  ocrxt-builds-it-separately)
FetchContent_Declare(libpng
    GIT_REPOSITORY https://github.com/pnggroup/libpng.git
    GIT_TAG        ${OCRXT_LIBPNG_COMMIT}
    GIT_SHALLOW    FALSE
    SOURCE_SUBDIR  ocrxt-builds-it-separately)
FetchContent_Declare(libjpeg
    GIT_REPOSITORY https://github.com/libjpeg-turbo/libjpeg-turbo.git
    GIT_TAG        ${OCRXT_LIBJPEG_COMMIT}
    GIT_SHALLOW    FALSE
    SOURCE_SUBDIR  ocrxt-builds-it-separately)
FetchContent_Declare(leptonica
    GIT_REPOSITORY https://github.com/DanBloomberg/leptonica.git
    GIT_TAG        ${OCRXT_LEPTONICA_COMMIT}
    GIT_SHALLOW    FALSE
    SOURCE_SUBDIR  ocrxt-builds-it-separately)
FetchContent_Declare(tesseract
    GIT_REPOSITORY https://github.com/tesseract-ocr/tesseract.git
    GIT_TAG        ${OCRXT_TESSERACT_COMMIT}
    GIT_SHALLOW    FALSE
    SOURCE_SUBDIR  ocrxt-builds-it-separately)
FetchContent_Declare(cpu_features
    GIT_REPOSITORY https://github.com/google/cpu_features.git
    GIT_TAG        ${OCRXT_CPU_FEATURES_COMMIT}
    GIT_SHALLOW    FALSE
    SOURCE_SUBDIR  ocrxt-builds-it-separately)
if(NOT OCRXT_DEPS)
    FetchContent_MakeAvailable(zlib libpng libjpeg leptonica tesseract)
    if(ANDROID)
        FetchContent_MakeAvailable(cpu_features)
    endif()
endif()

include(ExternalProject)

if(OCRXT_DEPS)
    set(_ocx_prefix "${OCRXT_DEPS}")
else()
    set(_ocx_prefix "${CMAKE_CURRENT_BINARY_DIR}/ocr-deps")
endif()

# zlib 1.4 names its static library libzs.lib under MSVC and libzs.a under
# MinGW (its CMakeLists.txt adds an "s" on WIN32, and "lib" under MSVC), and
# CMake's FindZLIB looks for neither: Windows' first CI run of libpng's stage
# failed "Could NOT find ZLIB (missing: ZLIB_LIBRARY)". So every stage, and
# the shim (PNGConfig.cmake asks for ZLIB again), is TOLD the file, never
# left to search for it.
if(MSVC)
    set(_ocx_zlib_lib "${_ocx_prefix}/lib/libzs.lib")
elseif(WIN32)
    set(_ocx_zlib_lib "${_ocx_prefix}/lib/libzs.a")
else()
    set(_ocx_zlib_lib "${_ocx_prefix}/lib/libz.a")
endif()

# What every stage is handed: the prefix to install into and search, static
# position-independent libraries, the static C runtime on Windows (the shim
# uses it too; a mismatch is LNK2038), and what a cross build hands down:
# the toolchain (Android's NDK file, vcpkg's), the ABI, the macOS slice and
# floor, the 32-bit flags of an -m32 build. A list crosses ExternalProject
# with "|" for ";".
string(REPLACE ";" "|" _ocx_archs "${CMAKE_OSX_ARCHITECTURES}")
string(REPLACE ";" "|" _ocx_roots "${CMAKE_FIND_ROOT_PATH}")
set(_ocx_common
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_PREFIX=${_ocx_prefix}
    -DCMAKE_PREFIX_PATH=${_ocx_prefix}
    -DCMAKE_INSTALL_LIBDIR=lib
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    -DBUILD_SHARED_LIBS=OFF
    -DZLIB_LIBRARY=${_ocx_zlib_lib}
    -DZLIB_INCLUDE_DIR=${_ocx_prefix}/include
    -DCMAKE_POLICY_DEFAULT_CMP0091=NEW
    "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded"
    "-DCMAKE_C_FLAGS=${CMAKE_C_FLAGS}"
    "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
    -DCMAKE_C_VISIBILITY_PRESET=hidden
    -DCMAKE_CXX_VISIBILITY_PRESET=hidden
    -DCMAKE_VISIBILITY_INLINES_HIDDEN=ON)
if(CMAKE_TOOLCHAIN_FILE)
    list(APPEND _ocx_common -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE})
else()
    list(APPEND _ocx_common -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
                            -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
endif()
set(_ocx_forward ANDROID_ABI ANDROID_PLATFORM ANDROID_STL CMAKE_OSX_DEPLOYMENT_TARGET)
# The system's name only for a cross build: handed to a native one it makes
# the stage think it is cross-compiling, and Tesseract's try_run then fails.
if(CMAKE_CROSSCOMPILING)
    list(APPEND _ocx_forward CMAKE_SYSTEM_NAME CMAKE_SYSTEM_PROCESSOR)
endif()
foreach(_v ${_ocx_forward})
    if(DEFINED ${_v} AND NOT "${${_v}}" STREQUAL "")
        list(APPEND _ocx_common "-D${_v}=${${_v}}")
    endif()
endforeach()
if(_ocx_archs)
    list(APPEND _ocx_common "-DCMAKE_OSX_ARCHITECTURES=${_ocx_archs}")
endif()
# The NDK's toolchain confines find_package to its sysroot; the prefix is
# added to the roots it may search, or no stage would find the one before.
if(ANDROID OR _ocx_roots)
    if(_ocx_roots)
        list(APPEND _ocx_common "-DCMAKE_FIND_ROOT_PATH=${_ocx_prefix}|${_ocx_roots}")
    else()
        list(APPEND _ocx_common "-DCMAKE_FIND_ROOT_PATH=${_ocx_prefix}")
    endif()
endif()

function(ocx_stage name)
    cmake_parse_arguments(S "" "" "ARGS;DEPENDS" ${ARGN})
    ExternalProject_Add(${name}_build
        SOURCE_DIR       "${${name}_SOURCE_DIR}"
        BINARY_DIR       "${CMAKE_CURRENT_BINARY_DIR}/ocr-build/${name}"
        LIST_SEPARATOR   |
        CMAKE_GENERATOR  "${CMAKE_GENERATOR}"
        CMAKE_GENERATOR_PLATFORM "${CMAKE_GENERATOR_PLATFORM}"
        CMAKE_ARGS       ${_ocx_common} ${S_ARGS}
        BUILD_COMMAND    ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release
        INSTALL_COMMAND  ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release --target install
        DEPENDS          ${S_DEPENDS}
        USES_TERMINAL_BUILD TRUE)
endfunction()

if(NOT OCRXT_DEPS)
    ocx_stage(zlib ARGS
        -DZLIB_BUILD_TESTING=OFF -DZLIB_BUILD_SHARED=OFF -DZLIB_BUILD_STATIC=ON)
    ocx_stage(libpng DEPENDS zlib_build ARGS
        -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF -DPNG_FRAMEWORK=OFF
        -DZLIB_ROOT=${_ocx_prefix})
    ocx_stage(libjpeg ARGS
        -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_TURBOJPEG=OFF -DWITH_TOOLS=OFF
        -DWITH_TESTS=OFF -DWITH_SIMD=OFF)
    ocx_stage(leptonica DEPENDS zlib_build libpng_build libjpeg_build ARGS
        -DSW_BUILD=OFF -DBUILD_PROG=OFF -DENABLE_ZLIB=ON -DENABLE_PNG=ON -DENABLE_JPEG=ON
        -DENABLE_GIF=OFF -DENABLE_TIFF=OFF -DENABLE_WEBP=OFF -DENABLE_OPENJPEG=OFF
        -DZLIB_ROOT=${_ocx_prefix})
    set(_ocx_tess_deps leptonica_build)
    set(_ocx_tess_args "")
    # Tesseract chooses its SIMD code (NEON, or SSE and AVX) by
    # CMAKE_SYSTEM_PROCESSOR, and reads CMAKE_OSX_ARCHITECTURES only when no
    # processor is set, which a native build always has: the x86_64 slice
    # built on an arm64 Mac compiled NEON code, and its link failed
    # (IntSimdMatrix::intSimdMatrixNEON undefined for x86_64, native-ocrxt's
    # first macOS run). A slice for another processor than the host's is
    # therefore built as the cross build it is, for that processor; its
    # try_run is answered by LEPT_TIFF_RESULT below.
    list(LENGTH CMAKE_OSX_ARCHITECTURES _ocx_nslices)
    if(APPLE AND _ocx_nslices EQUAL 1
       AND NOT CMAKE_OSX_ARCHITECTURES STREQUAL CMAKE_HOST_SYSTEM_PROCESSOR)
        list(APPEND _ocx_tess_args -DCMAKE_SYSTEM_NAME=Darwin
            -DCMAKE_SYSTEM_PROCESSOR=${CMAKE_OSX_ARCHITECTURES})
    endif()
    if(ANDROID)
        ocx_stage(cpu_features ARGS
            -DBUILD_TESTING=OFF -DBUILD_EXECUTABLE=OFF -DENABLE_INSTALL=ON)
        list(APPEND _ocx_tess_deps cpu_features_build)
        list(APPEND _ocx_tess_args
            -DCpuFeaturesNdkCompat_DIR=${_ocx_prefix}/lib/cmake/CpuFeaturesNdkCompat)
    endif()
    ocx_stage(tesseract DEPENDS ${_ocx_tess_deps} ARGS
        -DBUILD_TRAINING_TOOLS=OFF -DBUILD_TESTS=OFF -DDISABLE_ARCHIVE=ON -DDISABLE_CURL=ON
        -DDISABLE_TIFF=ON -DGRAPHICS_DISABLED=ON -DDISABLED_LEGACY_ENGINE=ON
        -DOPENMP_BUILD=OFF -DENABLE_NATIVE=OFF -DENABLE_CCACHE=OFF -DINSTALL_CONFIGS=OFF
        -DENABLE_PRECOMPILED_HEADERS=OFF
        # Tesseract RUNS a program to ask whether Leptonica reads TIFF, which
        # a cross build cannot; the answer is no (non-zero), as built above.
        -DLEPT_TIFF_RESULT=1
        -DLeptonica_DIR=${_ocx_prefix}/lib/cmake/leptonica
        ${_ocx_tess_args})
endif()

# The shim, the second stage: src/CMakeLists.txt against the prefix,
# writing ocrxt.<ext> into this build's own folder. It is built every time
# (BUILD_ALWAYS), so an edit to the shim is never left unbuilt.
set(_ocx_shim_args ${_ocx_common}
    -DOCRXT_OUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}
    -DOCRXT_SANITIZE=${OCRXT_SANITIZE})
if(OCRXT_SANITIZE)
    list(TRANSFORM _ocx_shim_args REPLACE "^-DCMAKE_BUILD_TYPE=Release$" "-DCMAKE_BUILD_TYPE=Debug")
endif()
if(OCRXT_DEPS)
    set(_ocx_shim_depends "")
else()
    set(_ocx_shim_depends tesseract_build)
endif()
set(_ocx_lib "${CMAKE_CURRENT_BINARY_DIR}/ocrxt${CMAKE_SHARED_LIBRARY_SUFFIX}")
set(_ocx_implib "${CMAKE_CURRENT_BINARY_DIR}/ocrxt${CMAKE_IMPORT_LIBRARY_SUFFIX}")
ExternalProject_Add(ocrxt_build
    SOURCE_DIR       "${CMAKE_CURRENT_SOURCE_DIR}/src"
    BINARY_DIR       "${CMAKE_CURRENT_BINARY_DIR}/ocr-build/shim"
    LIST_SEPARATOR   |
    CMAKE_GENERATOR  "${CMAKE_GENERATOR}"
    CMAKE_GENERATOR_PLATFORM "${CMAKE_GENERATOR_PLATFORM}"
    CMAKE_ARGS       ${_ocx_shim_args}
    BUILD_COMMAND    ${CMAKE_COMMAND} --build <BINARY_DIR> --config $<IF:$<BOOL:${OCRXT_SANITIZE}>,Debug,Release>
    INSTALL_COMMAND  ""
    BUILD_ALWAYS     TRUE
    DEPENDS          ${_ocx_shim_depends}
    BUILD_BYPRODUCTS "${_ocx_lib}"
    USES_TERMINAL_BUILD TRUE)

# The library as a target of this build, for the test to link.
add_library(ocrxt SHARED IMPORTED GLOBAL)
set_target_properties(ocrxt PROPERTIES IMPORTED_LOCATION "${_ocx_lib}")
if(WIN32)
    set_target_properties(ocrxt PROPERTIES IMPORTED_IMPLIB "${_ocx_implib}")
endif()
add_dependencies(ocrxt ocrxt_build)

# ---------------------------------------------------------------------------
# The runtime smoke test: every export, through the same C entry points the
# binding uses. Its recognition half needs English language data: name the
# folder that holds eng.traineddata in OCRXT_TEST_TESSDATA (docs/building.md).
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DOCRXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --output-on-failure -C Release
# ---------------------------------------------------------------------------
if(OCRXT_BUILD_TESTS)
    enable_testing()
    add_executable(ocrxt_smoke tests/smoke_test.c)
    set_target_properties(ocrxt_smoke PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/$<0:>")
    target_link_libraries(ocrxt_smoke PRIVATE ocrxt)
    target_compile_definitions(ocrxt_smoke PRIVATE
        "OCRXT_FIXTURES=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures\"")
    if(UNIX)
        target_link_libraries(ocrxt_smoke PRIVATE m)
        # The library sits beside the test; find it there wherever the
        # folder is moved (the Android run pushes both to the device).
        set_target_properties(ocrxt_smoke PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
        if(APPLE)
            set_target_properties(ocrxt_smoke PROPERTIES BUILD_RPATH "@loader_path")
        endif()
    endif()
    if(MSVC)
        target_compile_definitions(ocrxt_smoke PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(ocrxt_smoke PRIVATE -Wall -Wextra)
    endif()
    if(OCRXT_SANITIZE STREQUAL "address")
        target_compile_options(ocrxt_smoke PRIVATE -fsanitize=address,undefined
                                                   -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
        target_link_options(ocrxt_smoke PRIVATE -fsanitize=address,undefined)
    endif()
    add_test(NAME smoke COMMAND ocrxt_smoke WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
