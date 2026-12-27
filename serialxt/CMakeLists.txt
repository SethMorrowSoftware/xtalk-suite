cmake_minimum_required(VERSION 3.22)
project(serialxt LANGUAGES C)

# ---------------------------------------------------------------------------
# serialxt - serial ports (an Arduino or other board on USB, a USB-to-serial
# adapter, a Bluetooth serial device, a built-in COM port) for OpenXTalk
# (OXT) and the xTalk family, also compatible with LiveCode 9.6.3+. The C
# shim (src/serial_shim.c) and ONE backend for the system's own serial
# ports are built into ONE loadable library named "serialxt":
#
#   serialxt.so (Linux) / serialxt.dylib (macOS) / serialxt.dll (Windows)
#
# bundled inside the extension under src/code/<arch>-<platform>/, so the
# engine resolves the binding's "c:serialxt>" foreign handlers through the
# revLibraryMapping.
#
# NOTHING IS VENDORED. The backends talk to the system directly: termios
# (and termios2 for any speed) on Linux, termios and IOKit on macOS, the
# Win32 communications API with overlapped I/O on Windows. On any other
# system the library is the simulated ports alone (SRX_NO_BACKEND).
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSERIALXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --build-config Release --output-on-failure
# ---------------------------------------------------------------------------

option(SERIALXT_BUILD_TESTS "Build the serialxt runtime tests" OFF)
set(SERIALXT_SANITIZE "" CACHE STRING
    "Sanitizer: '', 'address' (ASan + UBSan; ASan alone with Visual C++) or 'thread' (TSan, gcc or clang)")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# The Windows library carries the C runtime (static CRT): a PC without the
# Visual C++ Redistributable loads it. Nothing it allocates is freed by the
# engine (text and bytes out are copied by the binding), so a private CRT is
# safe.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Hidden by default: only SRX_API symbols leave the library.
set(CMAKE_C_VISIBILITY_PRESET hidden)

if(SERIALXT_SANITIZE STREQUAL "address" AND MSVC)
    # Its DLL is beside cl.exe: that folder has to be on the PATH of a test.
    add_compile_options(/fsanitize=address /Zi)
elseif(SERIALXT_SANITIZE STREQUAL "address")
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
elseif(SERIALXT_SANITIZE STREQUAL "thread")
    # Every open port has a thread: this is the build that watches the two
    # of them share the buffers.
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=thread)
endif()

# ---------------------------------------------------------------------------
# The library, under its BARE name (no "lib"): the name the tree holds on
# every platform and, on Linux, the soname the engine's dlopen asks for.
# ---------------------------------------------------------------------------
add_library(serialxt SHARED src/serial_shim.c)

if(WIN32)
    target_sources(serialxt PRIVATE src/serial_win.c)
    # the list of ports with their descriptions is SetupAPI's
    target_link_libraries(serialxt PRIVATE setupapi advapi32)
elseif(APPLE)
    target_sources(serialxt PRIVATE src/serial_posix.c)
    # the list of ports is IOKit's
    target_link_libraries(serialxt PRIVATE "-framework IOKit" "-framework CoreFoundation")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(serialxt PRIVATE src/serial_posix.c src/serial_linux_termios2.c)
else()
    target_compile_definitions(serialxt PRIVATE SRX_NO_BACKEND=1)
endif()

if(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(serialxt PRIVATE Threads::Threads)
endif()

set_target_properties(serialxt PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    OUTPUT_NAME "serialxt"
    PREFIX "")

if(MSVC)
    target_compile_options(serialxt PRIVATE /W3)
    target_compile_definitions(serialxt PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(serialxt PRIVATE -Wall -Wextra)
    if(NOT WIN32)
        target_compile_definitions(serialxt PRIVATE _GNU_SOURCE _DEFAULT_SOURCE)
    endif()
endif()
if(MINGW)
    # A DLL that needs no libgcc or libwinpthread DLL beside it.
    target_link_options(serialxt PRIVATE -static-libgcc -static)
endif()

# Export srx_* and nothing else (src/serialxt.map says why). The map is the
# one source for GNU ld and, by the pattern below, for ld64.
set(_srx_version_script "${CMAKE_CURRENT_SOURCE_DIR}/src/serialxt.map")
if(APPLE)
    set(_srx_exported "${CMAKE_CURRENT_BINARY_DIR}/serialxt.exported_symbols")
    file(WRITE "${_srx_exported}" "_srx_*\n")
    target_link_options(serialxt PRIVATE "-Wl,-exported_symbols_list,${_srx_exported}")
elseif(UNIX)
    include(CheckLinkerFlag)
    check_linker_flag(C "-Wl,--version-script=${_srx_version_script}" SRX_HAVE_VERSION_SCRIPT)
    if(SRX_HAVE_VERSION_SCRIPT)
        target_link_options(serialxt PRIVATE "-Wl,--version-script=${_srx_version_script}")
        set_target_properties(serialxt PROPERTIES LINK_DEPENDS "${_srx_version_script}")
    endif()
endif()

# ---------------------------------------------------------------------------
# The runtime tests. The first two link the built library and call it
# through the same C entry points the binding uses.
#   smoke   every export: the simulated ports to the microsecond (their
#           clock is stepped), every refusal, and then the system's own
#           serial code for real, over a pseudo terminal on Linux and macOS
#           and over whatever ports the machine has on Windows
#           (SERIALXT_TEST_PORT names one port to open; a second,
#           SERIALXT_TEST_PEER, is its other end, SERIALXT_TEST_ECHO says that
#           it hears itself, SERIALXT_TEST_SEND that nobody answers there)
#   fuzz    random calls with random arguments; must end without a crash or
#           a leak
# The others compile the sources they test into themselves, with the system
# around them made up: the ports of a machine that no test machine is.
#   backend the shim over a backend of the test's own: a list with an
#           Arduino on it, boards that come and go, a device that gives
#           every answer a device can
#   settings what a port is left with when it refuses a speed or a shape: the
#           system's own code for it, over a driver of the test's own that
#           keeps the rules of the system it is built on
#   device  the rest of the system's own code, the port's thread with it,
#           over a device of the test's own: lines, breaks, errors, a slow
#           driver, a pulled plug, and the stack and the thread at one device
#           in one moment
#   sysfs   Linux only: the listing over a /sys/class/tty of the test's own,
#           laid out as the kernel lays out USB, Bluetooth and built-in ports
#   winlist Windows only: the listing over a registry and a setup database of
#           the test's own, with an Arduino, a clone behind a hub, FTDI
#           adapters and a paired Bluetooth device in them
#   maclist macOS only: the listing over a registry of the test's own, with an
#           Arduino, a clone behind a hub and paired Bluetooth devices in it
# Two more are built on Linux and are NOT ctest's: they plug made-up devices
# into the kernel that runs them. tests/vm/run.py gives them, and the smoke
# test, a virtual machine of their own.
#   drivers   the kernel's own USB serial, FTDI and 16550 drivers
#   bluetooth the kernel's own Bluetooth serial ports
# ---------------------------------------------------------------------------
if(SERIALXT_BUILD_TESTS)
    enable_testing()
    set(_srx_tests smoke fuzz backend)
    foreach(_test smoke fuzz)
        add_executable(serialxt_${_test} tests/${_test}_test.c)
        target_link_libraries(serialxt_${_test} PRIVATE serialxt)
    endforeach()
    add_executable(serialxt_backend tests/backend_test.c src/serial_shim.c)
    target_include_directories(serialxt_backend PRIVATE src)
    if(WIN32 OR APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
        list(APPEND _srx_tests settings device)
        # these are serial_posix.c or serial_win.c too: the test includes it
        foreach(_test settings device)
            add_executable(serialxt_${_test} tests/${_test}_test.c src/serial_shim.c)
            target_include_directories(serialxt_${_test} PRIVATE src)
            if(WIN32)
                target_link_libraries(serialxt_${_test} PRIVATE setupapi advapi32)
            elseif(APPLE)
                target_link_libraries(serialxt_${_test} PRIVATE "-framework IOKit" "-framework CoreFoundation")
            endif()
        endforeach()
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        list(APPEND _srx_tests sysfs)
        add_executable(serialxt_sysfs tests/sysfs_test.c
            src/serial_shim.c src/serial_posix.c src/serial_linux_termios2.c)
        # folders of the test's own, below the one it runs in
        target_compile_definitions(serialxt_sysfs PRIVATE
            "SRX_SYSFS_TTY=\"sys/class/tty\"" "SRX_DEV_NODES=\"dev\"")
    endif()
    if(WIN32)
        list(APPEND _srx_tests winlist)
        # this one is serial_win.c too: the test includes it
        add_executable(serialxt_winlist tests/winlist_test.c src/serial_shim.c)
        target_include_directories(serialxt_winlist PRIVATE src)
        target_link_libraries(serialxt_winlist PRIVATE setupapi advapi32)
    endif()
    if(APPLE)
        list(APPEND _srx_tests maclist)
        # and this one is serial_posix.c
        add_executable(serialxt_maclist tests/maclist_test.c src/serial_shim.c)
        target_include_directories(serialxt_maclist PRIVATE src)
        target_link_libraries(serialxt_maclist PRIVATE "-framework IOKit" "-framework CoreFoundation")
    endif()
    foreach(_test IN LISTS _srx_tests)
        set_target_properties(serialxt_${_test} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
        if(NOT WIN32)
            # the smoke test reads a pseudo terminal's far end on a thread,
            # and the shim's lock is a pthread one
            target_link_libraries(serialxt_${_test} PRIVATE Threads::Threads)
        endif()
        if(MSVC)
            target_compile_definitions(serialxt_${_test} PRIVATE _CRT_SECURE_NO_WARNINGS)
        elseif(NOT WIN32)
            target_compile_definitions(serialxt_${_test} PRIVATE _GNU_SOURCE _DEFAULT_SOURCE)
        endif()
        if(MINGW)
            target_link_options(serialxt_${_test} PRIVATE -static-libgcc -static)
        endif()
        add_test(NAME ${_test} COMMAND serialxt_${_test})
    endforeach()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        foreach(_test drivers bluetooth)
            add_executable(serialxt_${_test} tests/vm/${_test}_test.c)
            target_include_directories(serialxt_${_test} PRIVATE tests)
            target_compile_options(serialxt_${_test} PRIVATE -Wall -Wextra)
            target_link_libraries(serialxt_${_test} PRIVATE serialxt Threads::Threads)
            set_target_properties(serialxt_${_test} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
        endforeach()
    endif()
endif()
