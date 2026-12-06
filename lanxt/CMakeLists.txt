cmake_minimum_required(VERSION 3.22)
project(lanxt LANGUAGES C)

# ---------------------------------------------------------------------------
# lanxt - mDNS and DNS-SD (Bonjour, zeroconf) for OpenXTalk (OXT) and the
# xTalk family, also compatible with LiveCode 9.6.3+: a stack announces a
# service on the local network and finds the ones other machines announce.
# The C shim (src/lan_shim.c) over the vendored mjansson/mdns (one public
# domain header, src/third_party/mdns/mdns.h) is built into ONE loadable
# library named "lanxt":
#
#   lanxt.so (Linux) / lanxt.dylib (macOS) / lanxt.dll (Windows)
#
# bundled inside the extension under src/code/<arch>-<platform>/, so the
# engine resolves the binding's "c:lanxt>" foreign handlers through the
# revLibraryMapping. It starts no thread: the stack polls it.
#
# Desktop only. A browser has no UDP, and an Android app hears multicast
# only while it holds a Wi-Fi MulticastLock, which is Java's to take.
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLANXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --build-config Release --output-on-failure
# ---------------------------------------------------------------------------

option(LANXT_BUILD_TESTS "Build the lanxt runtime tests" OFF)
set(LANXT_SANITIZE "" CACHE STRING "Sanitizer: '' or 'address' (ASan + UBSan, gcc or clang)")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# The Windows library carries the C runtime (static CRT): a PC without the
# Visual C++ Redistributable loads it. Nothing it allocates is freed by the
# engine (text out is copied by the binding), so a private CRT is safe.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Hidden by default: only LNX_API symbols leave the library.
set(CMAKE_C_VISIBILITY_PRESET hidden)

if(LANXT_SANITIZE STREQUAL "address")
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# The library, under its BARE name (no "lib"): the name the tree holds on
# every platform and, on Linux, the soname the engine's dlopen asks for.
# ---------------------------------------------------------------------------
add_library(lanxt SHARED src/lan_shim.c)
# mdns.h is a third party's: -isystem keeps -Wall -Wextra about our own code.
target_include_directories(lanxt SYSTEM PRIVATE src/third_party/mdns)

set_target_properties(lanxt PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    OUTPUT_NAME "lanxt"
    PREFIX "")

if(WIN32)
    # Winsock, and GetAdaptersAddresses for the list of interfaces.
    target_link_libraries(lanxt PRIVATE ws2_32 iphlpapi)
endif()

if(MSVC)
    target_compile_options(lanxt PRIVATE /W3)
    target_compile_definitions(lanxt PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(lanxt PRIVATE -Wall -Wextra)
    # getifaddrs, IFF_* and clock_gettime need a feature-test macro on glibc
    # under -std=c11.
    target_compile_definitions(lanxt PRIVATE _GNU_SOURCE _DEFAULT_SOURCE)
    if(APPLE)
        target_compile_definitions(lanxt PRIVATE _DARWIN_C_SOURCE)
    endif()
endif()

# Export lnx_* and nothing else (src/lanxt.map says why). The map is the one
# source for GNU ld and, by the pattern below, for ld64.
set(_lnx_version_script "${CMAKE_CURRENT_SOURCE_DIR}/src/lanxt.map")
if(APPLE)
    set(_lnx_exported "${CMAKE_CURRENT_BINARY_DIR}/lanxt.exported_symbols")
    file(WRITE "${_lnx_exported}" "_lnx_*\n")
    target_link_options(lanxt PRIVATE "-Wl,-exported_symbols_list,${_lnx_exported}")
elseif(UNIX)
    include(CheckLinkerFlag)
    check_linker_flag(C "-Wl,--version-script=${_lnx_version_script}" LNX_HAVE_VERSION_SCRIPT)
    if(LNX_HAVE_VERSION_SCRIPT)
        target_link_options(lanxt PRIVATE "-Wl,--version-script=${_lnx_version_script}")
        set_target_properties(lanxt PROPERTIES LINK_DEPENDS "${_lnx_version_script}")
    endif()
endif()

# ---------------------------------------------------------------------------
# The runtime tests. Both link the built library and call it through the same
# C entry points the binding uses.
#   smoke   every export: announce, browse, late joiners, changes, goodbyes,
#           expiry, hand-built and damaged packets, handles; then real
#           multicast where the machine has it
#   fuzz    random calls and random packets; must end without a crash or a
#           leak
# ---------------------------------------------------------------------------
if(LANXT_BUILD_TESTS)
    enable_testing()
    foreach(_test smoke fuzz)
        add_executable(lanxt_${_test} tests/${_test}_test.c)
        set_target_properties(lanxt_${_test} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
        target_link_libraries(lanxt_${_test} PRIVATE lanxt)
        if(WIN32)
            target_link_libraries(lanxt_${_test} PRIVATE ws2_32)
        endif()
        if(MSVC)
            target_compile_definitions(lanxt_${_test} PRIVATE _CRT_SECURE_NO_WARNINGS)
        else()
            target_compile_definitions(lanxt_${_test} PRIVATE _GNU_SOURCE _DEFAULT_SOURCE)
        endif()
        add_test(NAME ${_test} COMMAND lanxt_${_test})
    endforeach()
endif()
