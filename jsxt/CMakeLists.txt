cmake_minimum_required(VERSION 3.22)
project(jsxt LANGUAGES C)

# ---------------------------------------------------------------------------
# jsxt - QuickJS-ng (a small, complete JavaScript engine) for OpenXTalk (OXT)
# and the xTalk family, also compatible with LiveCode 9.6.3+. This builds the
# C shim (src/js_shim.c) and QuickJS-ng into ONE loadable library named
# "jsxt", or for the web into a static archive (below). webpxt/CMakeLists.txt
# is this file's ancestor.
# ---------------------------------------------------------------------------

option(JSXT_BUILD_TESTS "Build the jsxt runtime tests" OFF)
option(JSXT_PLACE_IN_SRC
       "Web build only: copy jsxt.a into src/code/wasm32-emscripten/ after building" ON)
set(JSXT_SANITIZE "" CACHE STRING "Sanitizer: '' or 'address' (ASan + UBSan, gcc or clang)")

# The web build (wasm32-emscripten, below) is a release archive: optimised
# unless a build type is given.
if(EMSCRIPTEN AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# QuickJS is compiled into our shared library, so every object must be
# position-independent (box2dxt's lesson: the manylinux toolchain does not
# default to PIE). Not for the web build, whose archive is linked into the
# engine.
if(NOT EMSCRIPTEN)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

# The Windows libraries carry the C runtime (static CRT, as curlxt's do), so a
# PC without the Visual C++ Redistributable loads them.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(JSXT_SANITIZE STREQUAL "address")
    # Applies to QuickJS too (the options precede its target): a bad read
    # inside the engine on a hostile script is exactly what the lane is for.
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# Fetch QuickJS-ng, pinned to the COMMIT of its v0.18.0 tag (a tag can be
# moved; a commit id cannot). Bump JSXT_QUICKJS_COMMIT to update, then
# rebuild every platform (suite rule 5) and re-run the tests. The licence was
# read at this commit: LICENSE (MIT), carried in this member's LICENSE.
# -DFETCHCONTENT_SOURCE_DIR_QUICKJS=<checkout> builds from a local copy with
# no network.
#
# QuickJS-ng's own CMake is NOT used (SOURCE_SUBDIR names a folder that does
# not exist, so the checkout is populated and nothing is added): it builds
# command-line tools and tests this member has no use for, and the engine is
# four C files, listed below. quickjs-libc.c (files, processes, the os and
# std modules) is deliberately NOT one of them: a script in jsxt can reach
# nothing outside its context.
# ---------------------------------------------------------------------------
set(JSXT_QUICKJS_VERSION "0.18.0")
set(JSXT_QUICKJS_COMMIT "d7215b0ad3fc2c562e8317fd9bca058fd4863804")
include(FetchContent)
FetchContent_Declare(
    quickjs
    GIT_REPOSITORY https://github.com/quickjs-ng/quickjs.git
    GIT_TAG        ${JSXT_QUICKJS_COMMIT}
    SOURCE_SUBDIR  jsxt-fetch-only
)
FetchContent_MakeAvailable(quickjs)

set(_jsx_quickjs_sources
    "${quickjs_SOURCE_DIR}/dtoa.c"
    "${quickjs_SOURCE_DIR}/libregexp.c"
    "${quickjs_SOURCE_DIR}/libunicode.c"
    "${quickjs_SOURCE_DIR}/quickjs.c")
foreach(_source IN LISTS _jsx_quickjs_sources)
    if(NOT EXISTS "${_source}")
        message(FATAL_ERROR "QuickJS-ng has no ${_source}: have its files changed at the pinned commit?")
    endif()
endforeach()

# The web archive must be the same bytes wherever it is built: no debug
# info, and the build folder's path (where QuickJS is fetched to) mapped
# away. Set before the target exists, so it reaches it.
if(EMSCRIPTEN)
    add_compile_options(-g0 "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build")
endif()

# QuickJS as an object library: the definitions its own CMake gives it, and
# no warning of a pinned third party's ever fails this build.
add_library(jsxt_quickjs OBJECT ${_jsx_quickjs_sources})
set_target_properties(jsxt_quickjs PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS ON
    C_VISIBILITY_PRESET hidden
    COMPILE_WARNING_AS_ERROR OFF)
target_compile_definitions(jsxt_quickjs PRIVATE QUICKJS_NG_BUILD _GNU_SOURCE)
if(WIN32)
    target_compile_definitions(jsxt_quickjs PRIVATE WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601
                               _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
endif()
if(MSVC)
    # QuickJS-ng's own flags for cl: C11 atomics, and its warnings off.
    target_compile_options(jsxt_quickjs PRIVATE /experimental:c11atomics /w)
else()
    target_compile_options(jsxt_quickjs PRIVATE -w)
endif()

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads)

# ---------------------------------------------------------------------------
# The web build: wasm32-emscripten. A browser loads no library, so for
# OXT-Beyond's web IDE the shim is linked INTO the engine, which keeps a table
# of the libraries compiled into it and finds "c:jsxt>jsx_..." there by name.
# What is built is a static archive, jsxt.a, holding ONE relocatable object:
# the shim and QuickJS, linked together (emcc -r), plus a table of the
# symbols the binding names:
#
#     const struct { const char *symbol; void *address; } *
#     jsxt_web_exports(void);       /* ends with { NULL, NULL } */
#
# The table is GENERATED from every `binds to "c:jsxt>NAME"` of src/jsxt.lcb,
# so it cannot drift from the binding, and compiled in ONE translation unit
# with src/js_shim.c (which it includes), so a bind with no shim function is
# a compile error, never a missing symbol found in a browser. This is
# box2dxt's mechanism, unchanged.
# ---------------------------------------------------------------------------
if(EMSCRIPTEN)
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/jsxt.lcb" _jsx_lcb)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 "${CMAKE_CURRENT_SOURCE_DIR}/src/jsxt.lcb")
    string(REGEX MATCHALL "binds to \"c:jsxt>[A-Za-z_][A-Za-z0-9_]*" _jsx_binds "${_jsx_lcb}")
    set(_jsx_symbols "")
    foreach(_bind IN LISTS _jsx_binds)
        string(REGEX REPLACE ".*>" "" _symbol "${_bind}")
        list(APPEND _jsx_symbols "${_symbol}")
    endforeach()
    list(REMOVE_DUPLICATES _jsx_symbols)
    list(SORT _jsx_symbols)
    list(LENGTH _jsx_symbols _jsx_count)
    if(_jsx_count EQUAL 0)
        message(FATAL_ERROR "src/jsxt.lcb binds no c:jsxt> symbol: is the regular expression stale?")
    endif()
    set(_jsx_rows "")
    foreach(_symbol IN LISTS _jsx_symbols)
        string(APPEND _jsx_rows "\t{ \"${_symbol}\", (void *)${_symbol} },\n")
    endforeach()
    set(_jsx_exports_c "${CMAKE_CURRENT_BINARY_DIR}/jsxt_web_exports.c")
    file(CONFIGURE OUTPUT "${_jsx_exports_c}" @ONLY CONTENT
"/* GENERATED by CMakeLists.txt from src/jsxt.lcb: the shim, and the
 * @_jsx_count@ symbols the binding binds to, for OXT-Beyond's web engine. */
#include \"js_shim.c\"

struct jsx_web_export { const char *symbol; void *address; };

static const struct jsx_web_export k_jsx_web_exports[] = {
@_jsx_rows@\t{ NULL, NULL },
};

JSX_API const struct jsx_web_export *jsxt_web_exports(void);
JSX_API const struct jsx_web_export *jsxt_web_exports(void)
{
\treturn k_jsx_web_exports;
}
")
    message(STATUS "jsxt web exports: ${_jsx_count} symbols from src/jsxt.lcb")

    # -g0 and the prefix maps keep the build folder's path out of the object,
    # so the same source and Emscripten give the same archive anywhere.
    add_library(jsxt_web_objects OBJECT "${_jsx_exports_c}")
    target_include_directories(jsxt_web_objects PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_include_directories(jsxt_web_objects SYSTEM PRIVATE "${quickjs_SOURCE_DIR}")
    set_target_properties(jsxt_web_objects PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
    target_compile_options(jsxt_web_objects PRIVATE
        -Os -g0 -Wall -Wextra -Werror=implicit-function-declaration
        "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=jsxt"
        "-ffile-prefix-map=${CMAKE_CURRENT_BINARY_DIR}=build")
    set(_jsx_web_object "${CMAKE_CURRENT_BINARY_DIR}/jsxt-web.o")
    set(_jsx_web_archive "${CMAKE_CURRENT_BINARY_DIR}/jsxt.a")
    add_custom_command(
        OUTPUT "${_jsx_web_archive}"
        COMMAND ${CMAKE_COMMAND} -E rm -f "${_jsx_web_object}" "${_jsx_web_archive}"
        COMMAND ${CMAKE_C_COMPILER} -r -o "${_jsx_web_object}"
                "$<TARGET_OBJECTS:jsxt_web_objects>" "$<TARGET_OBJECTS:jsxt_quickjs>"
        COMMAND ${CMAKE_AR} rcsD "${_jsx_web_archive}" "${_jsx_web_object}"
        DEPENDS jsxt_web_objects jsxt_quickjs
                "$<TARGET_OBJECTS:jsxt_web_objects>" "$<TARGET_OBJECTS:jsxt_quickjs>"
        COMMAND_EXPAND_LISTS
        COMMENT "Linking jsxt.a for the web (shim + QuickJS, one object)"
        VERBATIM)
    add_custom_target(jsxt_web ALL DEPENDS "${_jsx_web_archive}")

    # The web tests: the same two programs, linked against the ARCHIVE and
    # run by node (ctest), so what is tested is the file that would ship.
    if(JSXT_BUILD_TESTS)
        enable_testing()
        find_program(JSXT_NODE node REQUIRED)
        foreach(_test smoke fuzz)
            add_executable(jsxt_${_test} tests/${_test}_test.c)
            add_dependencies(jsxt_${_test} jsxt_web)
            set_target_properties(jsxt_${_test} PROPERTIES SUFFIX ".js"
                                  C_STANDARD 11 C_STANDARD_REQUIRED ON)
            target_link_libraries(jsxt_${_test} PRIVATE "${_jsx_web_archive}")
            target_link_options(jsxt_${_test} PRIVATE -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=node
                                -sSTACK_SIZE=1048576)
            add_test(NAME ${_test} COMMAND "${JSXT_NODE}" "$<TARGET_FILE:jsxt_${_test}>")
        endforeach()
    endif()

    if(JSXT_PLACE_IN_SRC)
        set(_jsx_bundle_dir "${CMAKE_CURRENT_SOURCE_DIR}/src/code/wasm32-emscripten")
        add_custom_command(TARGET jsxt_web POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_jsx_bundle_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_jsx_web_archive}" "${_jsx_bundle_dir}/jsxt.a"
            COMMENT "Bundling jsxt.a -> src/code/wasm32-emscripten/"
            VERBATIM)
    endif()
    return()
endif()

# ---------------------------------------------------------------------------
# The shim + QuickJS, linked into a single shared library under its BARE
# name: jsxt.so (Linux, Android), jsxt.dylib (macOS), jsxt.dll (Windows). The
# bare name is the one the tree holds on every platform and, on Linux, the
# soname the engine's dlopen asks for. The LCB bind string "c:jsxt>..."
# resolves to it.
# ---------------------------------------------------------------------------
add_library(jsxt SHARED src/js_shim.c $<TARGET_OBJECTS:jsxt_quickjs>)
# QuickJS's header is a third party's: -isystem keeps -Wall -Wextra about our
# own code (playbook section 9).
target_include_directories(jsxt SYSTEM PRIVATE "${quickjs_SOURCE_DIR}")

set_target_properties(jsxt PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_VISIBILITY_PRESET hidden      # export only the JSX_API shim symbols
    PREFIX ""
    OUTPUT_NAME "jsxt"
)

# Keep the shim warning-clean (these flags apply only to js_shim.c).
if(MSVC)
    target_compile_options(jsxt PRIVATE /W3 /experimental:c11atomics)
    target_compile_definitions(jsxt PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(jsxt PRIVATE -Wall -Wextra)
    target_compile_definitions(jsxt PRIVATE _GNU_SOURCE)
    # QuickJS calls libm, and glibc before 2.34 keeps it (and the thread
    # library its Atomics use) apart from libc.
    if(NOT APPLE)
        target_link_libraries(jsxt PRIVATE m)
    endif()
endif()
if(Threads_FOUND)
    target_link_libraries(jsxt PRIVATE Threads::Threads)
endif()
target_link_libraries(jsxt PRIVATE ${CMAKE_DL_LIBS})

# Export jsx_* and nothing else (src/jsxt.map says why). The map is the one
# source for GNU ld and, by the pattern below, for ld64 (which takes wildcards
# in an exported-symbols list). On Windows only JSX_API functions carry
# dllexport (QuickJS's JS_EXTERN is empty there without BUILDING_QJS_SHARED),
# so the DLL's table is the same list.
set(_jsx_version_script "${CMAKE_CURRENT_SOURCE_DIR}/src/jsxt.map")
if(APPLE)
    set(_jsx_exported "${CMAKE_CURRENT_BINARY_DIR}/jsxt.exported_symbols")
    file(WRITE "${_jsx_exported}" "_jsx_*\n")
    target_link_options(jsxt PRIVATE "-Wl,-exported_symbols_list,${_jsx_exported}")
elseif(UNIX)
    include(CheckLinkerFlag)
    check_linker_flag(C "-Wl,--version-script=${_jsx_version_script}" JSX_HAVE_VERSION_SCRIPT)
    if(JSX_HAVE_VERSION_SCRIPT)
        target_link_options(jsxt PRIVATE "-Wl,--version-script=${_jsx_version_script}")
        set_target_properties(jsxt PROPERTIES LINK_DEPENDS "${_jsx_version_script}")
    endif()
endif()

# ---------------------------------------------------------------------------
# The runtime tests. Both link the built library and call it through the same
# C entry points the binding uses.
#   smoke   every export: values both ways, errors, limits, modules, timers,
#           promises, events, handles
#   fuzz    random and damaged scripts and random calls; must end without a
#           crash or a leak
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DJSXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --output-on-failure
# ---------------------------------------------------------------------------
if(JSXT_BUILD_TESTS)
    enable_testing()
    foreach(_test smoke fuzz)
        add_executable(jsxt_${_test} tests/${_test}_test.c)
        set_target_properties(jsxt_${_test} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
        target_link_libraries(jsxt_${_test} PRIVATE jsxt)
        if(MSVC)
            target_compile_definitions(jsxt_${_test} PRIVATE _CRT_SECURE_NO_WARNINGS)
        else()
            target_link_libraries(jsxt_${_test} PRIVATE m)
        endif()
        add_test(NAME ${_test} COMMAND jsxt_${_test})
    endforeach()
endif()
