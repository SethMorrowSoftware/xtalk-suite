cmake_minimum_required(VERSION 3.22)
project(spellxt LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# spellxt - Hunspell (the spell checker of LibreOffice, Firefox and Chrome)
# for OpenXTalk (OXT) and the xTalk family, also compatible with LiveCode
# 9.6.3+. This builds the C++ shim (src/spell_shim.cpp) and Hunspell's library
# into ONE loadable library named "spellxt", or for the web into a static
# archive (below). jsxt/CMakeLists.txt is this file's ancestor, and
# barcodext's for what a C++ library needs on the web.
#
# No dictionary is built in or fetched: a stack downloads the ones it needs
# (docs/getting-started.md), and the tests write a small one of their own.
# ---------------------------------------------------------------------------

option(SPELLXT_BUILD_TESTS "Build the spellxt runtime tests" OFF)
option(SPELLXT_PLACE_IN_SRC
       "Web build only: copy spellxt.a into src/code/wasm32-emscripten/ after building" ON)
set(SPELLXT_SANITIZE "" CACHE STRING "Sanitizer: '' or 'address' (ASan + UBSan, gcc or clang)")

# The web build (wasm32-emscripten, below) is a release archive: optimised
# unless a build type is given.
if(EMSCRIPTEN AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Hunspell is compiled into our shared library, so every object must be
# position-independent (box2dxt's lesson: the manylinux toolchain does not
# default to PIE). Not for the web build, whose archive is linked into the
# engine.
if(NOT EMSCRIPTEN)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

# The Windows libraries carry the C and C++ runtimes (static CRT, as curlxt's
# do), so a PC without the Visual C++ Redistributable loads them.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Hunspell needs C++14 (its own CMake asks for cxx_std_14); the shim is
# written to the same standard so one flag covers both.
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(SPELLXT_SANITIZE STREQUAL "address")
    # Applies to Hunspell too (the options precede its target): a bad read
    # inside it on a hostile word is exactly what the lane is for.
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

if(EMSCRIPTEN)
    # The web archive must be the same bytes wherever it is built: no debug
    # info, and the build folder's path (where Hunspell is fetched to) mapped
    # away. Set before any target exists, so it reaches them all.
    add_compile_options(-g0 "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build")
    # Hunspell and the standard library THROW (a full memory, a bad index)
    # and the shim's firewall catches. Emscripten compiles `catch` out unless
    # told otherwise, and a throw then aborts the whole engine. -fexceptions
    # is the model OXT-Beyond's web engine is linked for (barcodext's
    # CMakeLists.txt has the whole reason); -fwasm-exceptions would not link
    # into it.
    add_compile_options(-fexceptions)
    add_link_options(-fexceptions)
endif()

# ---------------------------------------------------------------------------
# Fetch Hunspell, pinned to the COMMIT of its v1.7.6 tag (a tag can be moved;
# a commit id cannot). Bump SPELLXT_HUNSPELL_COMMIT to update, then rebuild
# every platform (suite rule 5) and re-run the tests. The licenses were read
# at this commit: license.hunspell (MPL 1.1 / GPL 2.0+ / LGPL 2.1+, used here
# under the MPL), license.myspell (BSD) and the note in phonet.cxx; all are
# carried in THIRD-PARTY-LICENSES.md, with where the source is.
# -DFETCHCONTENT_SOURCE_DIR_HUNSPELL=<checkout> builds from a local copy with
# no network.
#
# Hunspell's own CMake is NOT used (SOURCE_SUBDIR names a folder that does not
# exist, so the checkout is populated and nothing is added): it globs its
# sources, installs headers and writes package files this member has no use
# for. The library is the eleven .cxx files of src/hunspell, listed below,
# with the two definitions its CMake gives a static build. The command-line
# tools and the parsers under src/parsers and src/tools are NOT compiled.
# ---------------------------------------------------------------------------
set(SPELLXT_HUNSPELL_VERSION "1.7.6")
set(SPELLXT_HUNSPELL_COMMIT "15faca15532b34db3106d50f162e5edc2503d6d6")
include(FetchContent)
FetchContent_Declare(
    hunspell
    GIT_REPOSITORY https://github.com/hunspell/hunspell.git
    GIT_TAG        ${SPELLXT_HUNSPELL_COMMIT}
    SOURCE_SUBDIR  spellxt-fetch-only
)
FetchContent_MakeAvailable(hunspell)

set(_spx_hunspell_dir "${hunspell_SOURCE_DIR}/src/hunspell")
set(_spx_hunspell_sources "")
foreach(_name affentry affixmgr csutil filemgr hashmgr hunspell hunspelltrace hunzip phonet replist suggestmgr)
    list(APPEND _spx_hunspell_sources "${_spx_hunspell_dir}/${_name}.cxx")
endforeach()
foreach(_source IN LISTS _spx_hunspell_sources)
    if(NOT EXISTS "${_source}")
        message(FATAL_ERROR "Hunspell has no ${_source}: have its files changed at the pinned commit?")
    endif()
endforeach()
# A file this list does not know is a file that would be silently left out.
file(GLOB _spx_hunspell_all "${_spx_hunspell_dir}/*.cxx")
list(LENGTH _spx_hunspell_all _spx_hunspell_found)
list(LENGTH _spx_hunspell_sources _spx_hunspell_listed)
if(NOT _spx_hunspell_found EQUAL _spx_hunspell_listed)
    message(FATAL_ERROR "Hunspell's src/hunspell holds ${_spx_hunspell_found} .cxx files and this file lists "
                        "${_spx_hunspell_listed}: have its files changed at the pinned commit?")
endif()
# The version the shim reports is Hunspell's own header's; this only refuses
# a pin and a version that have drifted apart.
file(READ "${_spx_hunspell_dir}/hunversion.h" _spx_hunversion)
if(NOT _spx_hunversion MATCHES "HUNSPELL_VERSION_STRING \"${SPELLXT_HUNSPELL_VERSION}\"")
    message(FATAL_ERROR "Hunspell at ${SPELLXT_HUNSPELL_COMMIT} is not version ${SPELLXT_HUNSPELL_VERSION} "
                        "(src/hunspell/hunversion.h): bump both together")
endif()

# Hunspell as an object library: the definitions its own CMake gives a static
# build, its symbols hidden, and no warning of a pinned third party's ever
# fails this build.
add_library(spellxt_hunspell OBJECT ${_spx_hunspell_sources})
set_target_properties(spellxt_hunspell PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    COMPILE_WARNING_AS_ERROR OFF)
target_compile_definitions(spellxt_hunspell PRIVATE BUILDING_LIBHUNSPELL HUNSPELL_STATIC)
if(WIN32)
    target_compile_definitions(spellxt_hunspell PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
                               _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
endif()
if(MSVC)
    target_compile_options(spellxt_hunspell PRIVATE /w /EHsc /utf-8)
else()
    target_compile_options(spellxt_hunspell PRIVATE -w)
    if(WIN32)
        # csutil.cxx, myopen: every other test passes in such a build.
        message(WARNING "Hunspell opens a path as UTF-8 only where MSVC built it: this library will open "
                        "a dictionary in a folder named outside the system code page as one with no words. "
                        "The suite's own Windows libraries are built with MSVC.")
    endif()
endif()

# ---------------------------------------------------------------------------
# The web build: wasm32-emscripten. A browser loads no library, so for
# OXT-Beyond's web IDE the shim is linked INTO the engine, which keeps a table
# of the libraries compiled into it and finds "c:spellxt>spx_..." there by
# name. What is built is a static archive, spellxt.a, holding ONE relocatable
# object: the shim and Hunspell, linked together (em++ -r), plus a table of
# the symbols the binding names:
#
#     const struct { const char *symbol; void *address; } *
#     spellxt_web_exports(void);    /* ends with { NULL, NULL } */
#
# The table is GENERATED from every `binds to "c:spellxt>NAME"` of
# src/spellxt.lcb, so it cannot drift from the binding, and compiled in ONE
# translation unit with src/spell_shim.cpp (which it includes), so a bind
# with no shim function is a compile error, never a missing symbol found in a
# browser. This is box2dxt's mechanism, in barcodext's C++ form.
# ---------------------------------------------------------------------------
if(EMSCRIPTEN)
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/spellxt.lcb" _spx_lcb)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 "${CMAKE_CURRENT_SOURCE_DIR}/src/spellxt.lcb")
    string(REGEX MATCHALL "binds to \"c:spellxt>[A-Za-z_][A-Za-z0-9_]*" _spx_binds "${_spx_lcb}")
    set(_spx_symbols "")
    foreach(_bind IN LISTS _spx_binds)
        string(REGEX REPLACE ".*>" "" _symbol "${_bind}")
        list(APPEND _spx_symbols "${_symbol}")
    endforeach()
    list(REMOVE_DUPLICATES _spx_symbols)
    list(SORT _spx_symbols)
    list(LENGTH _spx_symbols _spx_count)
    if(_spx_count EQUAL 0)
        message(FATAL_ERROR "src/spellxt.lcb binds no c:spellxt> symbol: is the regular expression stale?")
    endif()
    set(_spx_rows "")
    foreach(_symbol IN LISTS _spx_symbols)
        string(APPEND _spx_rows "\t{ \"${_symbol}\", (void *)${_symbol} },\n")
    endforeach()
    set(_spx_exports_cpp "${CMAKE_CURRENT_BINARY_DIR}/spellxt_web_exports.cpp")
    file(CONFIGURE OUTPUT "${_spx_exports_cpp}" @ONLY CONTENT
"/* GENERATED by CMakeLists.txt from src/spellxt.lcb: the shim, and the
 * @_spx_count@ symbols the binding binds to, for OXT-Beyond's web engine. */
#include \"spell_shim.cpp\"

extern \"C\" {

struct spx_web_export { const char *symbol; void *address; };

static const struct spx_web_export k_spx_web_exports[] = {
@_spx_rows@\t{ nullptr, nullptr },
};

SPX_API const struct spx_web_export *spellxt_web_exports(void);
SPX_API const struct spx_web_export *spellxt_web_exports(void)
{
\treturn k_spx_web_exports;
}

} // extern \"C\"
")
    message(STATUS "spellxt web exports: ${_spx_count} symbols from src/spellxt.lcb")

    # -g0 and the prefix maps keep the build folder's path out of the object,
    # so the same source and Emscripten give the same archive anywhere.
    add_library(spellxt_web_objects OBJECT "${_spx_exports_cpp}")
    target_include_directories(spellxt_web_objects PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_include_directories(spellxt_web_objects SYSTEM PRIVATE "${_spx_hunspell_dir}")
    target_compile_definitions(spellxt_web_objects PRIVATE HUNSPELL_STATIC)
    target_compile_options(spellxt_web_objects PRIVATE
        -Os -g0 -Wall -Wextra
        "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=spellxt"
        "-ffile-prefix-map=${CMAKE_CURRENT_BINARY_DIR}=build")
    set(_spx_web_object "${CMAKE_CURRENT_BINARY_DIR}/spellxt-web.o")
    set(_spx_web_archive "${CMAKE_CURRENT_BINARY_DIR}/spellxt.a")
    add_custom_command(
        OUTPUT "${_spx_web_archive}"
        COMMAND ${CMAKE_COMMAND} -E rm -f "${_spx_web_object}" "${_spx_web_archive}"
        COMMAND ${CMAKE_CXX_COMPILER} -r -o "${_spx_web_object}"
                "$<TARGET_OBJECTS:spellxt_web_objects>" "$<TARGET_OBJECTS:spellxt_hunspell>"
        COMMAND ${CMAKE_AR} rcsD "${_spx_web_archive}" "${_spx_web_object}"
        DEPENDS spellxt_web_objects spellxt_hunspell
                "$<TARGET_OBJECTS:spellxt_web_objects>" "$<TARGET_OBJECTS:spellxt_hunspell>"
        COMMAND_EXPAND_LISTS
        COMMENT "Linking spellxt.a for the web (shim + Hunspell, one object)"
        VERBATIM)
    add_custom_target(spellxt_web ALL DEPENDS "${_spx_web_archive}")

    # The web tests: the same two programs, linked against the ARCHIVE and
    # run by node (ctest), so what is tested is the file that would ship.
    # They are C, linked by the C++ driver because the archive is C++.
    # NODERAWFS gives them the real file system: both write dictionaries and
    # open them again, and the smoke test reads a real one where a folder is
    # named.
    if(SPELLXT_BUILD_TESTS)
        enable_testing()
        find_program(SPELLXT_NODE node REQUIRED)
        foreach(_test smoke fuzz)
            add_executable(spellxt_${_test} tests/${_test}_test.c)
            add_dependencies(spellxt_${_test} spellxt_web)
            set_target_properties(spellxt_${_test} PROPERTIES SUFFIX ".js"
                                  C_STANDARD 11 C_STANDARD_REQUIRED ON LINKER_LANGUAGE CXX)
            target_link_libraries(spellxt_${_test} PRIVATE "${_spx_web_archive}")
            target_link_options(spellxt_${_test} PRIVATE -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=node
                                -sNODERAWFS=1 -sSTACK_SIZE=1048576)
            add_test(NAME ${_test} COMMAND "${SPELLXT_NODE}" "$<TARGET_FILE:spellxt_${_test}>")
        endforeach()
    endif()

    if(SPELLXT_PLACE_IN_SRC)
        set(_spx_bundle_dir "${CMAKE_CURRENT_SOURCE_DIR}/src/code/wasm32-emscripten")
        add_custom_command(TARGET spellxt_web POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_spx_bundle_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_spx_web_archive}" "${_spx_bundle_dir}/spellxt.a"
            COMMENT "Bundling spellxt.a -> src/code/wasm32-emscripten/"
            VERBATIM)
    endif()
    return()
endif()

# ---------------------------------------------------------------------------
# The shim + Hunspell, linked into a single shared library under its BARE
# name: spellxt.so (Linux, Android), spellxt.dylib (macOS), spellxt.dll
# (Windows). The bare name is the one the tree holds on every platform and,
# on Linux, the soname the engine's dlopen asks for. The LCB bind string
# "c:spellxt>..." resolves to it.
# ---------------------------------------------------------------------------
add_library(spellxt SHARED src/spell_shim.cpp $<TARGET_OBJECTS:spellxt_hunspell>)
# Hunspell's headers are a third party's: -isystem keeps -Wall -Wextra about
# our own code (playbook section 9).
target_include_directories(spellxt SYSTEM PRIVATE "${_spx_hunspell_dir}")
target_compile_definitions(spellxt PRIVATE HUNSPELL_STATIC)

set_target_properties(spellxt PROPERTIES
    CXX_VISIBILITY_PRESET hidden     # export only the SPX_API shim symbols
    VISIBILITY_INLINES_HIDDEN ON
    PREFIX ""
    OUTPUT_NAME "spellxt"
)

# Keep the shim warning-clean (these flags apply only to spell_shim.cpp).
if(MSVC)
    target_compile_options(spellxt PRIVATE /W3 /EHsc /utf-8)
    target_compile_definitions(spellxt PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(spellxt PRIVATE -Wall -Wextra)
endif()

# Linux carries its C++ runtime inside the library (torrentxt's "dominant
# portability win"): the engine that loads it is C, so no other C++ runtime
# is in the process to disagree with, and a distribution's libstdc++ never
# has to be new enough. The version script below keeps that runtime private.
# Android's comes from the toolchain (ANDROID_STL=c++_static,
# tools/build-android.sh); macOS and Windows have their own rules. Not under
# the sanitizer, whose runtime interposes on the C++ one.
if(UNIX AND NOT APPLE AND NOT ANDROID AND NOT SPELLXT_SANITIZE)
    target_link_options(spellxt PRIVATE -static-libstdc++ -static-libgcc)
endif()

# Android 5.0's memchr finds no char past ASCII on x86_64 (src/spell_shim.cpp,
# at __wrap_memchr, has the whole story), and the shim, Hunspell and the C++
# library all search text with it. The linker sends their calls to the shim's
# own function, which hands the device's memchr what it can find. To see that
# without a device (2026-12-26): build on Linux with -DANDROID=1 and
# -DCMAKE_SHARED_LINKER_FLAGS=-static-libstdc++ (Android's C++ library is
# linked in too), and run the smoke test with bionic's old function put before
# the machine's by LD_PRELOAD. Without the two lines below 294 checks fail.
if(ANDROID)
    target_compile_definitions(spellxt PRIVATE SPX_WRAP_MEMCHR)
    target_link_options(spellxt PRIVATE "-Wl,--wrap=memchr")
endif()

# Export spx_* and nothing else (src/spellxt.map says why). The map is the
# one source for GNU ld and, by the pattern below, for ld64 (which takes
# wildcards in an exported-symbols list). On Windows only SPX_API functions
# carry dllexport (Hunspell is built HUNSPELL_STATIC, so its LIBHUNSPELL_DLL_
# EXPORTED is empty), so the DLL's table is the same list.
set(_spx_version_script "${CMAKE_CURRENT_SOURCE_DIR}/src/spellxt.map")
if(APPLE)
    set(_spx_exported "${CMAKE_CURRENT_BINARY_DIR}/spellxt.exported_symbols")
    file(WRITE "${_spx_exported}" "_spx_*\n")
    target_link_options(spellxt PRIVATE "-Wl,-exported_symbols_list,${_spx_exported}")
elseif(UNIX)
    include(CheckLinkerFlag)
    check_linker_flag(CXX "-Wl,--version-script=${_spx_version_script}" SPX_HAVE_VERSION_SCRIPT)
    if(SPX_HAVE_VERSION_SCRIPT)
        target_link_options(spellxt PRIVATE "-Wl,--version-script=${_spx_version_script}")
        set_target_properties(spellxt PROPERTIES LINK_DEPENDS "${_spx_version_script}")
    endif()
endif()

# ---------------------------------------------------------------------------
# The runtime tests. Both link the built library and call it through the same
# C entry points the binding uses. They are C on purpose: the boundary is C.
#   smoke   every export: a dictionary of the test's own, words, suggestions,
#           a text's ranges with the engine's part played both ways, 8-bit
#           dictionaries, personal words, the catalog, refusals, handles
#   fuzz    random and damaged words, texts, calls and dictionaries; must end
#           without a crash or a leak
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSPELLXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --output-on-failure
# ---------------------------------------------------------------------------
if(SPELLXT_BUILD_TESTS)
    enable_testing()
    foreach(_test smoke fuzz)
        add_executable(spellxt_${_test} tests/${_test}_test.c)
        set_target_properties(spellxt_${_test} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
        target_link_libraries(spellxt_${_test} PRIVATE spellxt)
        if(MSVC)
            target_compile_definitions(spellxt_${_test} PRIVATE _CRT_SECURE_NO_WARNINGS)
        endif()
        add_test(NAME ${_test} COMMAND spellxt_${_test})
    endforeach()
endif()
