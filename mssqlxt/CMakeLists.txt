cmake_minimum_required(VERSION 3.22)
project(mssqlxt LANGUAGES C)

# ---------------------------------------------------------------------------
# mssqlxt - Microsoft SQL Server (and Azure SQL) for OpenXTalk (OXT) and the
# xTalk family, also compatible with LiveCode 9.6.3+, over FreeTDS's
# DB-Library. This builds TWO libraries that ship side by side:
#
#   mssqlxt.<ext>   the shim (src/mssql_shim.c), MIT, the one the binding
#                   loads; it holds no FreeTDS code
#   freetds.<ext>   FreeTDS's DB-Library (LGPL 2.0 or later), built here from
#                   a pinned commit; the shim loads it at run time from its own
#                   folder by full path (pdfxt's companion pattern)
#
# WHY TWO FILES. FreeTDS is LGPL and this suite is MIT. Kept as its own
# library, FreeTDS can be replaced by anyone who has the app (the LGPL's
# condition for using it from other code), and the MIT shim never contains
# it: the owner's rule for this member (2026-11-30). The shim compiles
# against FreeTDS's public headers only and finds each function by name.
# ---------------------------------------------------------------------------

option(MSSQLXT_BUILD_TESTS "Build the mssqlxt smoke test" OFF)
set(MSSQLXT_SANITIZE "" CACHE STRING "Sanitizer: '' or 'address' (ASan + UBSan, gcc or clang), the shim and tests only")
set(MSSQLXT_FREETDS_BUILD "" CACHE PATH
    "A finished build of the pinned FreeTDS (its build folder, made by this file): skips building it again")

if(EMSCRIPTEN)
    # A browser page cannot open a TCP connection to a SQL Server: there is
    # no socket to give FreeTDS. docs/building.md says what a web build
    # would need (a server of the app's own in between).
    message(FATAL_ERROR "mssqlxt has no web build: a browser cannot open a TDS connection (docs/building.md)")
endif()

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Static C runtime on Windows for BOTH libraries: no Visual C++
# Redistributable needed beside them.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_C_VISIBILITY_PRESET hidden)

# ---------------------------------------------------------------------------
# FreeTDS, pinned to the COMMIT its release tag names (a tag can be moved; a
# commit id cannot). Bump it, then rebuild every platform (suite rule 5), run
# the tests against a server, re-read src/freetds/prepare.cmake's edits and
# regenerate src/freetds/generated/ (tools/check-pins.py --regenerate).
#
#   FreeTDS 1.5.9   LGPL 2.0 or later   Brian Bruns, James K. Lowden,
#                                       Frediano Ziglio and the FreeTDS authors
#
# It is built by its own CMake, as a separate project, ALWAYS optimised, and
# only its DB-Library target (sybdb): no ODBC driver, no CT-Library, no tools.
# TLS is OpenSSL on every platform (FreeTDS has no Schannel): whatever
# find_package finds, which the release lanes point at the same pinned
# OpenSSL the suite's other TLS members link (THIRD-PARTY-LICENSES.md).
# -DFETCHCONTENT_SOURCE_DIR_FREETDS=<checkout> builds from a local copy.
# ---------------------------------------------------------------------------
set(MSSQLXT_FREETDS_COMMIT "5212de1c52dbf50c42576f575ed4ac23d12faaf0")  # v1.5.9

include(FetchContent)
FetchContent_Declare(freetds
    GIT_REPOSITORY https://github.com/FreeTDS/freetds.git
    GIT_TAG        ${MSSQLXT_FREETDS_COMMIT}
    GIT_SHALLOW    FALSE
    SOURCE_SUBDIR  mssqlxt-builds-it-separately)
FetchContent_MakeAvailable(freetds)

include(ExternalProject)

# ---------------------------------------------------------------------------
# A real iconv for FreeTDS where the platform has none (src/freetds/
# prepare.cmake, edit 2, says why each platform gets which). Both go INSIDE
# freetds.<ext>, the LGPL companion, never into the MIT shim.
#
#   win-iconv 0.0.11   public domain   Yukihiro Nakadaira   (Windows)
#   GNU libiconv 1.18  LGPL 2.1+       Bruno Haible         (Android)
# ---------------------------------------------------------------------------
set(MSSQLXT_WINICONV_COMMIT "70a279dcfe6318bbe63e019e33b3230b55c19762")  # v0.0.11
set(MSSQLXT_LIBICONV_VERSION "1.18")
set(MSSQLXT_LIBICONV_SHA256 "3b08f5f4f9b4eb82f151a7040bfd6fe6c6fb922efe4b1659c66ea933276965e8")
set(_msx_prepare_args "")
if(WIN32 AND NOT MSSQLXT_FREETDS_BUILD)
    FetchContent_Declare(winiconv
        GIT_REPOSITORY https://github.com/win-iconv/win-iconv.git
        GIT_TAG        ${MSSQLXT_WINICONV_COMMIT}
        GIT_SHALLOW    FALSE
        SOURCE_SUBDIR  mssqlxt-compiles-it-into-freetds)
    FetchContent_MakeAvailable(winiconv)
    set(_msx_prepare_args "-DWINICONV=${winiconv_SOURCE_DIR}")
endif()

get_property(_msx_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(_msx_multi)
    set(_msx_cfg_dir "/Release")
else()
    set(_msx_cfg_dir "")
endif()

if(MSSQLXT_FREETDS_BUILD)
    set(_msx_bin "${MSSQLXT_FREETDS_BUILD}")
else()
    set(_msx_bin "${CMAKE_CURRENT_BINARY_DIR}/freetds-build")
endif()

# FreeTDS names its library libsybdb (sybdb.dll on Windows); it ships as
# freetds.<ext>, the name the shim looks for first.
if(WIN32)
    set(_msx_sybdb "${_msx_bin}/src/dblib${_msx_cfg_dir}/sybdb.dll")
else()
    set(_msx_sybdb "${_msx_bin}/src/dblib/libsybdb${CMAKE_SHARED_LIBRARY_SUFFIX}")
endif()
set(_msx_companion "${CMAKE_CURRENT_BINARY_DIR}/freetds${CMAKE_SHARED_LIBRARY_SUFFIX}")

if(NOT MSSQLXT_FREETDS_BUILD)
    string(REPLACE ";" "|" _msx_archs "${CMAKE_OSX_ARCHITECTURES}")
    set(_msx_ldflags "${CMAKE_SHARED_LINKER_FLAGS}")
    if(UNIX AND NOT APPLE)
        # The static OpenSSL and FreeTDS's own internals stay inside
        # freetds.so: only DB-Library's db* functions are left to find.
        string(APPEND _msx_ldflags " -Wl,--exclude-libs,ALL")
    endif()
    set(_msx_args
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON
        -DCMAKE_POLICY_DEFAULT_CMP0091=NEW
        "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded"
        -DWITH_OPENSSL=ON
        -DENABLE_KRB5=OFF
        -DENABLE_ODBC_WIDE=OFF
        -DENABLE_ODBC_MARS=OFF
        -DENABLE_MSDBLIB=OFF
        "-DCMAKE_C_FLAGS=${CMAKE_C_FLAGS}"
        "-DCMAKE_SHARED_LINKER_FLAGS=${_msx_ldflags}")
    if(CMAKE_TOOLCHAIN_FILE)
        list(APPEND _msx_args -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE})
    else()
        list(APPEND _msx_args -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER})
    endif()
    # What a cross build or a pinned OpenSSL hands down.
    foreach(_v ANDROID_ABI ANDROID_PLATFORM CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_SYSTEM_NAME
               CMAKE_SYSTEM_PROCESSOR VCPKG_TARGET_TRIPLET VCPKG_INSTALLED_DIR
               OPENSSL_ROOT_DIR OPENSSL_USE_STATIC_LIBS OPENSSL_INCLUDE_DIR
               OPENSSL_SSL_LIBRARY OPENSSL_CRYPTO_LIBRARY OPENSSL_MSVC_STATIC_RT)
        if(DEFINED ${_v} AND NOT "${${_v}}" STREQUAL "")
            list(APPEND _msx_args "-D${_v}=${${_v}}")
        endif()
    endforeach()
    # The NDK's toolchain confines find_package to its sysroot; the roots a
    # cross build adds (tools/build-android.sh: its OpenSSL) are a LIST, so
    # they cross as "|" (LIST_SEPARATOR below), never as a split argument.
    if(CMAKE_FIND_ROOT_PATH)
        string(REPLACE ";" "|" _msx_roots "${CMAKE_FIND_ROOT_PATH}")
        list(APPEND _msx_args "-DCMAKE_FIND_ROOT_PATH=${_msx_roots}")
    endif()
    if(_msx_archs)
        list(APPEND _msx_args "-DCMAKE_OSX_ARCHITECTURES=${_msx_archs}")
    endif()
    # Android: GNU libiconv, static, built for this ABI by its own configure
    # with the NDK's clang (the toolchain file's compiler and target).
    if(ANDROID)
        if(ANDROID_ABI STREQUAL "arm64-v8a")
            set(_msx_host aarch64-linux-android)
        elseif(ANDROID_ABI STREQUAL "armeabi-v7a")
            set(_msx_host armv7a-linux-androideabi)
        elseif(ANDROID_ABI STREQUAL "x86_64")
            set(_msx_host x86_64-linux-android)
        elseif(ANDROID_ABI STREQUAL "x86")
            set(_msx_host i686-linux-android)
        else()
            message(FATAL_ERROR "mssqlxt: no libiconv host for the Android ABI '${ANDROID_ABI}'")
        endif()
        set(_msx_iconv "${CMAKE_CURRENT_BINARY_DIR}/libiconv")
        set(_msx_cc "${CMAKE_C_COMPILER}")
        if(CMAKE_C_COMPILER_TARGET)
            string(APPEND _msx_cc " --target=${CMAKE_C_COMPILER_TARGET}")
        endif()
        ExternalProject_Add(libiconv_build
            URL              https://ftp.gnu.org/pub/gnu/libiconv/libiconv-${MSSQLXT_LIBICONV_VERSION}.tar.gz
            URL_HASH         SHA256=${MSSQLXT_LIBICONV_SHA256}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            CONFIGURE_COMMAND <SOURCE_DIR>/configure --host=${_msx_host} --prefix=${_msx_iconv}
                              --enable-static --disable-shared --disable-nls --with-pic
                              "CC=${_msx_cc}" "AR=${CMAKE_AR}" "RANLIB=${CMAKE_RANLIB}"
                              "CFLAGS=-O2 -fPIC"
            BUILD_COMMAND    make -j4
            INSTALL_COMMAND  make install
            BUILD_BYPRODUCTS "${_msx_iconv}/lib/libiconv.a")
        list(APPEND _msx_args
            "-DIconv_INCLUDE_DIR=${_msx_iconv}/include"
            "-DIconv_LIBRARY=${_msx_iconv}/lib/libiconv.a"
            -DIconv_IS_BUILT_IN=OFF)
    endif()
    ExternalProject_Add(freetds_build
        SOURCE_DIR       "${freetds_SOURCE_DIR}"
        BINARY_DIR       "${_msx_bin}"
        LIST_SEPARATOR   |
        PATCH_COMMAND    ${CMAKE_COMMAND} -DGENERATED=${CMAKE_CURRENT_SOURCE_DIR}/src/freetds/generated
                         ${_msx_prepare_args}
                         -P ${CMAKE_CURRENT_SOURCE_DIR}/src/freetds/prepare.cmake
        CMAKE_GENERATOR  "${CMAKE_GENERATOR}"
        CMAKE_GENERATOR_PLATFORM "${CMAKE_GENERATOR_PLATFORM}"
        CMAKE_ARGS       ${_msx_args}
        BUILD_COMMAND    ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release --target sybdb
        INSTALL_COMMAND  ""
        BUILD_BYPRODUCTS "${_msx_sybdb}"
        USES_TERMINAL_BUILD TRUE)
    if(ANDROID)
        add_dependencies(freetds_build libiconv_build)
    endif()
endif()

# The companion, beside the shim under its shipping name. `copy` follows a
# symlink, so on Unix this is the real file, not libsybdb.so's link.
add_custom_command(OUTPUT "${_msx_companion}"
    COMMAND ${CMAKE_COMMAND} -E copy "${_msx_sybdb}" "${_msx_companion}"
    DEPENDS "${_msx_sybdb}"
    COMMENT "freetds${CMAKE_SHARED_LIBRARY_SUFFIX}: FreeTDS's DB-Library beside the shim")
add_custom_target(freetds_companion ALL DEPENDS "${_msx_companion}")
if(NOT MSSQLXT_FREETDS_BUILD)
    add_dependencies(freetds_companion freetds_build)
endif()

# ---------------------------------------------------------------------------
# The shim. It compiles against FreeTDS's public headers (sybfront.h,
# sybdb.h and the tds_sysdep_public.h FreeTDS's configure writes) and links
# nothing of FreeTDS: every function is found by name in the companion.
# ---------------------------------------------------------------------------
add_library(mssqlxt SHARED src/mssql_shim.c)
add_dependencies(mssqlxt freetds_companion)
target_include_directories(mssqlxt SYSTEM PRIVATE
    "${freetds_SOURCE_DIR}/include" "${_msx_bin}/include")
set_target_properties(mssqlxt PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    PREFIX ""
    OUTPUT_NAME "mssqlxt"
    # One folder for every configuration (the `$<0:>` stops Visual Studio's
    # Release/ subfolder): the shim loads freetds.<ext> from its OWN folder,
    # and the companion is written to this one.
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/$<0:>"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/$<0:>")
target_link_libraries(mssqlxt PRIVATE ${CMAKE_DL_LIBS})
if(UNIX)
    target_link_libraries(mssqlxt PRIVATE m)
endif()
if(WIN32)
    target_link_libraries(mssqlxt PRIVATE ws2_32)
endif()

if(MSVC)
    target_compile_options(mssqlxt PRIVATE /W3 /utf-8)
    target_compile_definitions(mssqlxt PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(mssqlxt PRIVATE -Wall -Wextra)
endif()

if(MSSQLXT_SANITIZE STREQUAL "address")
    target_compile_options(mssqlxt PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all
                                           -fno-omit-frame-pointer -g)
    target_link_options(mssqlxt PRIVATE -fsanitize=address,undefined)
endif()

# Export msx_* and nothing else: src/mssqlxt.map for GNU ld, the same
# pattern for ld64; on Windows only LC_API functions carry dllexport.
set(_msx_version_script "${CMAKE_CURRENT_SOURCE_DIR}/src/mssqlxt.map")
if(APPLE)
    set(_msx_exported "${CMAKE_CURRENT_BINARY_DIR}/mssqlxt.exported_symbols")
    file(WRITE "${_msx_exported}" "_msx_*\n")
    target_link_options(mssqlxt PRIVATE "-Wl,-exported_symbols_list,${_msx_exported}" -Wl,-dead_strip)
elseif(UNIX)
    target_link_options(mssqlxt PRIVATE "-Wl,--version-script=${_msx_version_script}" -Wl,--gc-sections)
    set_target_properties(mssqlxt PROPERTIES LINK_DEPENDS "${_msx_version_script}")
endif()

# ---------------------------------------------------------------------------
# The smoke test: every export, offline, then against a live server when
# MSSQLXT_TEST_SERVER names one (tests/smoke_test.c says how).
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DMSSQLXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --output-on-failure -C Release
# ---------------------------------------------------------------------------
if(MSSQLXT_BUILD_TESTS)
    enable_testing()
    add_executable(mssqlxt_smoke tests/smoke_test.c)
    set_target_properties(mssqlxt_smoke PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/$<0:>")
    target_link_libraries(mssqlxt_smoke PRIVATE mssqlxt)
    if(UNIX)
        target_link_libraries(mssqlxt_smoke PRIVATE m)
    endif()
    if(MSVC)
        target_compile_definitions(mssqlxt_smoke PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(mssqlxt_smoke PRIVATE -Wall -Wextra)
    endif()
    if(MSSQLXT_SANITIZE STREQUAL "address")
        target_compile_options(mssqlxt_smoke PRIVATE -fsanitize=address,undefined
                                                     -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
        target_link_options(mssqlxt_smoke PRIVATE -fsanitize=address,undefined)
    endif()
    add_test(NAME smoke COMMAND mssqlxt_smoke WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
