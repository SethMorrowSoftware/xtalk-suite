cmake_minimum_required(VERSION 3.22)
project(duckdbxt LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# duckdbxt - DuckDB, the in-process SQL database, for OpenXTalk (OXT) and the
# xTalk family, also compatible with LiveCode 9.6.3+. This builds DuckDB from
# source at a pinned commit (with its core functions, Parquet and JSON
# compiled in) and the C++ shim (src/duckdb_shim.cpp) into ONE loadable
# library named "duckdbxt". xlsxt/CMakeLists.txt and barcodext's are this
# file's ancestors.
# ---------------------------------------------------------------------------

option(DUCKDBXT_BUILD_TESTS "Build the duckdbxt runtime smoke test" OFF)
set(DUCKDBXT_SANITIZE "" CACHE STRING "Sanitizer: '' or 'address' (ASan + UBSan, gcc or clang), the shim and tests only")
set(DUCKDBXT_DUCKDB_BUILD "" CACHE PATH
    "A finished build of the pinned DuckDB (its build folder, made with this file's options): skips building it again")

if(EMSCRIPTEN)
    # DuckDB compiles to WebAssembly (duckdb-wasm), but the web engine links
    # a member's archive into its own module: tens of megabytes of DuckDB in
    # every web stack, and threads a browser page may not have. Not done
    # here; docs/building.md says what a web build would need.
    message(FATAL_ERROR "duckdbxt has no web build yet (docs/building.md)")
endif()

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Static C runtime on Windows, as DuckDB's own CMake chooses: no Visual C++
# Redistributable needed, and the two halves agree (a mismatch is LNK2038).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

# ---------------------------------------------------------------------------
# DuckDB, pinned to the COMMIT its release tag names (a tag can be moved; a
# commit id cannot). Bump it, then rebuild every platform (suite rule 5), run
# the tests and read THIRD-PARTY-LICENSES.md against the new tree's
# LICENSE and third_party/. tools/check-pins.py holds the docs to this line.
#
#   DuckDB 1.5.6   MIT   DuckDB Foundation and contributors
#
# WHY ITS OWN CMAKE RUNS, AS A SEPARATE BUILD. DuckDB is about a thousand
# C++ files and two dozen third-party libraries; its build is the only one
# that knows them. It expects to be the top-level project, so it is built by
# ExternalProject into its own folder and only its static libraries are
# linked here. It is ALWAYS built optimised: a debug DuckDB is too slow to
# test with, and the sanitizer lane sanitizes the shim, not DuckDB.
#
# What is compiled in (src/duckdbxt_extensions.cmake): DuckDB's core
# functions and Parquet (on in every DuckDB build) and JSON. Loading or
# installing any other extension is compiled OUT (DISABLE_EXTENSION_LOAD):
# INSTALL would download code and LOAD would run a file from disk, and an
# extension a stack can name is not something this library should run.
# -DFETCHCONTENT_SOURCE_DIR_DUCKDB=<checkout> builds from a local copy.
# ---------------------------------------------------------------------------
set(DUCKDBXT_DUCKDB_COMMIT "069cc9f9b5be802405797faecc284961b07c70ef")  # v1.5.6
set(DUCKDBXT_DUCKDB_DESCRIBE "v1.5.6-0-g069cc9f9b5")

include(FetchContent)
FetchContent_Declare(duckdb
    GIT_REPOSITORY https://github.com/duckdb/duckdb.git
    GIT_TAG        ${DUCKDBXT_DUCKDB_COMMIT}
    GIT_SHALLOW    FALSE
    SOURCE_SUBDIR  duckdbxt-builds-it-separately)
FetchContent_MakeAvailable(duckdb)

# Three faults of 1.5.6 that could end an Android app as it opened a database,
# corrected in the fetched source; the file says what each one was.
include("${CMAKE_CURRENT_SOURCE_DIR}/src/duckdb_edits.cmake")
ddx_edit_duckdb("${duckdb_SOURCE_DIR}")

include(ExternalProject)

get_property(_ddx_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(_ddx_multi)
    set(_ddx_cfg_dir "/Release")
else()
    set(_ddx_cfg_dir "")
endif()

if(DUCKDBXT_DUCKDB_BUILD)
    set(_ddx_bin "${DUCKDBXT_DUCKDB_BUILD}")
else()
    set(_ddx_bin "${CMAKE_CURRENT_BINARY_DIR}/duckdb-build")
endif()

set(_ddx_pre "${CMAKE_STATIC_LIBRARY_PREFIX}")
set(_ddx_suf "${CMAKE_STATIC_LIBRARY_SUFFIX}")
# In link order: the generated loader names the extensions, which need the
# core, which needs nothing of theirs.
set(_ddx_libs
    "${_ddx_bin}/extension${_ddx_cfg_dir}/${_ddx_pre}duckdb_generated_extension_loader${_ddx_suf}"
    "${_ddx_bin}/extension/json${_ddx_cfg_dir}/${_ddx_pre}json_extension${_ddx_suf}"
    "${_ddx_bin}/extension/core_functions${_ddx_cfg_dir}/${_ddx_pre}core_functions_extension${_ddx_suf}"
    "${_ddx_bin}/extension/parquet${_ddx_cfg_dir}/${_ddx_pre}parquet_extension${_ddx_suf}"
    "${_ddx_bin}/src${_ddx_cfg_dir}/${_ddx_pre}duckdb_static${_ddx_suf}")

if(NOT DUCKDBXT_DUCKDB_BUILD)
    # What a cross build hands down: the toolchain (Android's NDK file), the
    # ABI, the macOS slices and floor, the 32-bit flags of an -m32 build.
    # A list value crosses ExternalProject with "|" for ";".
    string(REPLACE ";" "|" _ddx_archs "${CMAKE_OSX_ARCHITECTURES}")
    # On Windows DuckDB compiles every DUCKDB_API class and function
    # __declspec(dllexport) unless DUCKDB_STATIC_BUILD is defined
    # (duckdb/common/winapi.hpp, duckdb.h), and its static library keeps those
    # marks: linked in, they made duckdbxt.dll export 3546 C++ names beside
    # ddx_* (release run 46602098157, check-binary-freshness). Defined for the
    # whole DuckDB build, only LC_API functions carry dllexport.
    set(_ddx_c_flags "${CMAKE_C_FLAGS}")
    set(_ddx_cxx_flags "${CMAKE_CXX_FLAGS}")
    if(WIN32)
        string(APPEND _ddx_c_flags " -DDUCKDB_STATIC_BUILD")
        string(APPEND _ddx_cxx_flags " -DDUCKDB_STATIC_BUILD")
    endif()
    set(_ddx_args
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON
        -DBUILD_SHELL=OFF
        -DBUILD_UNITTESTS=OFF
        -DBUILD_BENCHMARKS=OFF
        -DENABLE_SANITIZER=OFF
        -DENABLE_UBSAN=OFF
        -DDISABLE_EXTENSION_LOAD=ON
        -DDUCKDB_EXTENSION_CONFIGS=${CMAKE_CURRENT_SOURCE_DIR}/src/duckdbxt_extensions.cmake
        -DOVERRIDE_GIT_DESCRIBE=${DUCKDBXT_DUCKDB_DESCRIBE}
        "-DCMAKE_C_FLAGS=${_ddx_c_flags}"
        "-DCMAKE_CXX_FLAGS=${_ddx_cxx_flags}"
        -DCMAKE_C_VISIBILITY_PRESET=hidden
        -DCMAKE_CXX_VISIBILITY_PRESET=hidden
        -DCMAKE_VISIBILITY_INLINES_HIDDEN=ON)
    if(CMAKE_TOOLCHAIN_FILE)
        list(APPEND _ddx_args -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE})
    else()
        list(APPEND _ddx_args -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
                              -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
    endif()
    foreach(_v ANDROID_ABI ANDROID_PLATFORM ANDROID_STL CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_SYSTEM_NAME
               CMAKE_SYSTEM_PROCESSOR)
        if(DEFINED ${_v} AND NOT "${${_v}}" STREQUAL "")
            list(APPEND _ddx_args "-D${_v}=${${_v}}")
        endif()
    endforeach()
    if(_ddx_archs)
        list(APPEND _ddx_args "-DCMAKE_OSX_ARCHITECTURES=${_ddx_archs}")
    endif()
    ExternalProject_Add(duckdb_build
        SOURCE_DIR       "${duckdb_SOURCE_DIR}"
        BINARY_DIR       "${_ddx_bin}"
        LIST_SEPARATOR   |
        CMAKE_GENERATOR  "${CMAKE_GENERATOR}"
        CMAKE_GENERATOR_PLATFORM "${CMAKE_GENERATOR_PLATFORM}"
        CMAKE_ARGS       ${_ddx_args}
        BUILD_COMMAND    ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release
                         --target duckdb_static json_extension core_functions_extension
                                  parquet_extension duckdb_generated_extension_loader
        INSTALL_COMMAND  ""
        BUILD_BYPRODUCTS ${_ddx_libs}
        USES_TERMINAL_BUILD TRUE)
    # ExternalProject does not watch the source: a changed edit rebuilds it.
    ExternalProject_Add_StepDependencies(duckdb_build build
        "${CMAKE_CURRENT_SOURCE_DIR}/src/duckdb_edits.cmake")
endif()

add_library(duckdbxt SHARED src/duckdb_shim.cpp)
if(NOT DUCKDBXT_DUCKDB_BUILD)
    add_dependencies(duckdbxt duckdb_build)
endif()
target_include_directories(duckdbxt SYSTEM PRIVATE "${duckdb_SOURCE_DIR}/src/include")
# DUCKDB_STATIC_BUILD: duckdb.h's functions are in this library, not
# imported from a DuckDB DLL (it decides __declspec(dllimport) on Windows).
target_compile_definitions(duckdbxt PRIVATE DUCKDB_STATIC_BUILD)

find_package(Threads REQUIRED)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND NOT APPLE)
    # GNU ld reads archives once, left to right; the loader and the
    # extensions call into the core and back.
    target_link_libraries(duckdbxt PRIVATE -Wl,--start-group ${_ddx_libs} -Wl,--end-group)
else()
    target_link_libraries(duckdbxt PRIVATE ${_ddx_libs})
endif()
target_link_libraries(duckdbxt PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
if(WIN32)
    target_link_libraries(duckdbxt PRIVATE ws2_32 rstrtmgr bcrypt)
endif()
if(ANDROID)
    target_link_libraries(duckdbxt PRIVATE log)
endif()

set_target_properties(duckdbxt PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    PREFIX ""
    OUTPUT_NAME "duckdbxt")

if(MSVC)
    target_compile_options(duckdbxt PRIVATE /W3 /EHsc /utf-8)
    target_compile_definitions(duckdbxt PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(duckdbxt PRIVATE -Wall -Wextra)
endif()

if(DUCKDBXT_SANITIZE STREQUAL "address")
    target_compile_options(duckdbxt PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all
                                            -fno-omit-frame-pointer -g)
    target_link_options(duckdbxt PRIVATE -fsanitize=address,undefined)
endif()

# Linux carries its C++ runtime inside the library (barcodext's and
# torrentxt's rule): the engine that loads it is C, and a distribution's
# libstdc++ never has to be new enough. The version script keeps it private.
# Android's comes from the toolchain (ANDROID_STL=c++_static).
if(UNIX AND NOT APPLE AND NOT ANDROID AND NOT DUCKDBXT_SANITIZE)
    target_link_options(duckdbxt PRIVATE -static-libstdc++ -static-libgcc)
endif()

# Export ddx_* and nothing else: DuckDB's thousands of C++ symbols (and its
# own C API, duckdb_*) stay inside. src/duckdbxt.map for GNU ld, the same
# pattern for ld64; on Windows only LC_API functions carry dllexport.
set(_ddx_version_script "${CMAKE_CURRENT_SOURCE_DIR}/src/duckdbxt.map")
if(APPLE)
    set(_ddx_exported "${CMAKE_CURRENT_BINARY_DIR}/duckdbxt.exported_symbols")
    file(WRITE "${_ddx_exported}" "_ddx_*\n")
    target_link_options(duckdbxt PRIVATE "-Wl,-exported_symbols_list,${_ddx_exported}" -Wl,-dead_strip)
elseif(UNIX)
    target_link_options(duckdbxt PRIVATE "-Wl,--version-script=${_ddx_version_script}" -Wl,--gc-sections)
    set_target_properties(duckdbxt PROPERTIES LINK_DEPENDS "${_ddx_version_script}")
endif()

# ---------------------------------------------------------------------------
# The runtime smoke test: every export, through the same C entry points the
# binding uses.
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DDUCKDBXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --output-on-failure -C Release
# ---------------------------------------------------------------------------
if(DUCKDBXT_BUILD_TESTS)
    enable_testing()
    add_executable(duckdbxt_smoke tests/smoke_test.c)
    set_target_properties(duckdbxt_smoke PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
    target_link_libraries(duckdbxt_smoke PRIVATE duckdbxt)
    if(MSVC)
        target_compile_definitions(duckdbxt_smoke PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(duckdbxt_smoke PRIVATE -Wall -Wextra)
    endif()
    if(DUCKDBXT_SANITIZE STREQUAL "address")
        target_compile_options(duckdbxt_smoke PRIVATE -fsanitize=address,undefined
                                                      -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
        target_link_options(duckdbxt_smoke PRIVATE -fsanitize=address,undefined)
    endif()
    add_test(NAME smoke COMMAND duckdbxt_smoke WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

    # Opening a database where the system refuses the process its cgroup's
    # limits, as Android does (src/duckdb_edits.cmake). The test answers the
    # library's stat() and open() itself, so its own must be exported.
    if(UNIX AND NOT APPLE)
        add_executable(duckdbxt_cgroup tests/cgroup_test.c)
        set_target_properties(duckdbxt_cgroup PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON
                                                         ENABLE_EXPORTS ON
                                                         C_VISIBILITY_PRESET default)
        target_compile_options(duckdbxt_cgroup PRIVATE -Wall -Wextra)
        target_link_libraries(duckdbxt_cgroup PRIVATE duckdbxt ${CMAKE_DL_LIBS})
        if(DUCKDBXT_SANITIZE STREQUAL "address")
            target_link_options(duckdbxt_cgroup PRIVATE -fsanitize=address,undefined)
        endif()
        add_test(NAME cgroup COMMAND duckdbxt_cgroup WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    endif()
endif()
