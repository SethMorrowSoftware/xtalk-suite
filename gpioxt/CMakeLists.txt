cmake_minimum_required(VERSION 3.22)
project(gpioxt LANGUAGES C)

# ---------------------------------------------------------------------------
# gpioxt - the GPIO pins, I2C buses and SPI buses of a Raspberry Pi (or any
# Linux board with a GPIO character device) for OpenXTalk (OXT) and the
# xTalk family, also compatible with LiveCode 9.6.3+. The C shim
# (src/gpio_shim.c) over the vendored joan2937/lg (public domain,
# src/third_party/lg) is built into ONE loadable library named "gpioxt":
#
#   gpioxt.so (Linux) / gpioxt.dylib (macOS) / gpioxt.dll (Windows)
#
# bundled inside the extension under src/code/<arch>-<platform>/, so the
# engine resolves the binding's "c:gpioxt>" foreign handlers through the
# revLibraryMapping.
#
# HARDWARE IS LINUX ONLY. On Linux lg is compiled in (GPX_HAVE_LG) and the
# library reaches real pins. On Windows and macOS the library is the
# SIMULATOR alone (a chip, an I2C device and an SPI device in memory), so a
# stack can be written and tried on a desk and then carried to the board.
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGPIOXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --build-config Release --output-on-failure
# ---------------------------------------------------------------------------

option(GPIOXT_BUILD_TESTS "Build the gpioxt runtime tests" OFF)
set(GPIOXT_SANITIZE "" CACHE STRING "Sanitizer: '' or 'address' (ASan + UBSan, gcc or clang)")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# The Windows library carries the C runtime (static CRT): a PC without the
# Visual C++ Redistributable loads it. Nothing it allocates is freed by the
# engine (text and bytes out are copied by the binding), so a private CRT is
# safe.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Hidden by default: only GPX_API symbols leave the library.
set(CMAKE_C_VISIBILITY_PRESET hidden)

if(GPIOXT_SANITIZE STREQUAL "address")
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

# Real pins: Linux, and not Android (an app there has no /dev/gpiochip).
set(GPIOXT_HAVE_LG OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(GPIOXT_HAVE_LG ON)
endif()

# ---------------------------------------------------------------------------
# The library, under its BARE name (no "lib"): the name the tree holds on
# every platform and, on Linux, the soname the engine's dlopen asks for.
# ---------------------------------------------------------------------------
add_library(gpioxt SHARED src/gpio_shim.c)

if(GPIOXT_HAVE_LG)
    # lg's library half (its Makefile's OBJ_LGPIO), compiled as it is. It is
    # a third party's: no -Wall here, and src/gpio_v2_compat.h is
    # force-included so that it builds against kernel headers older than
    # the interface it uses (that header says why and what holds it true).
    set(_lg src/third_party/lg)
    add_library(gpioxt_lg OBJECT
        ${_lg}/lgCtx.c ${_lg}/lgDbg.c ${_lg}/lgErr.c ${_lg}/lgGpio.c ${_lg}/lgHdl.c
        ${_lg}/lgI2C.c ${_lg}/lgNotify.c ${_lg}/lgPthAlerts.c ${_lg}/lgPthTx.c
        ${_lg}/lgSerial.c ${_lg}/lgSPI.c ${_lg}/lgThread.c ${_lg}/lgUtil.c)
    target_include_directories(gpioxt_lg PRIVATE ${_lg})
    target_compile_options(gpioxt_lg PRIVATE -w -include "${CMAKE_CURRENT_SOURCE_DIR}/src/gpio_v2_compat.h")
    target_compile_definitions(gpioxt_lg PRIVATE _GNU_SOURCE)
    target_sources(gpioxt PRIVATE $<TARGET_OBJECTS:gpioxt_lg>)
    target_include_directories(gpioxt SYSTEM PRIVATE ${_lg})
    target_compile_options(gpioxt PRIVATE -include "${CMAKE_CURRENT_SOURCE_DIR}/src/gpio_v2_compat.h")
    target_compile_definitions(gpioxt PRIVATE GPX_HAVE_LG=1)
    find_package(Threads REQUIRED)
    target_link_libraries(gpioxt PRIVATE Threads::Threads)
endif()

set_target_properties(gpioxt PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    OUTPUT_NAME "gpioxt"
    PREFIX "")

if(MSVC)
    target_compile_options(gpioxt PRIVATE /W3)
    target_compile_definitions(gpioxt PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(gpioxt PRIVATE -Wall -Wextra)
    target_compile_definitions(gpioxt PRIVATE _GNU_SOURCE _DEFAULT_SOURCE)
endif()

# Export gpx_* and nothing else (src/gpioxt.map says why). The map is the one
# source for GNU ld and, by the pattern below, for ld64.
set(_gpx_version_script "${CMAKE_CURRENT_SOURCE_DIR}/src/gpioxt.map")
if(APPLE)
    set(_gpx_exported "${CMAKE_CURRENT_BINARY_DIR}/gpioxt.exported_symbols")
    file(WRITE "${_gpx_exported}" "_gpx_*\n")
    target_link_options(gpioxt PRIVATE "-Wl,-exported_symbols_list,${_gpx_exported}")
elseif(UNIX)
    include(CheckLinkerFlag)
    check_linker_flag(C "-Wl,--version-script=${_gpx_version_script}" GPX_HAVE_VERSION_SCRIPT)
    if(GPX_HAVE_VERSION_SCRIPT)
        target_link_options(gpioxt PRIVATE "-Wl,--version-script=${_gpx_version_script}")
        set_target_properties(gpioxt PROPERTIES LINK_DEPENDS "${_gpx_version_script}")
    endif()
endif()

# ---------------------------------------------------------------------------
# The runtime tests. smoke and fuzz link the built library and call it
# through the same C entry points the binding uses.
#   smoke   every export on the simulator: pins, events, debounce, watchdog,
#           PWM, servo, pulses, I2C, SPI, handles and every refusal; then
#           real hardware where the environment names some (GPIOXT_TEST_*)
#   fuzz    random calls with random arguments; must end without a crash or
#           a leak
#   uapi    (Linux, where <linux/gpio.h> has the v2 interface) the compat
#           header against the kernel's own
# ---------------------------------------------------------------------------
if(GPIOXT_BUILD_TESTS)
    enable_testing()
    foreach(_test smoke fuzz)
        add_executable(gpioxt_${_test} tests/${_test}_test.c)
        set_target_properties(gpioxt_${_test} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
        target_link_libraries(gpioxt_${_test} PRIVATE gpioxt)
        if(MSVC)
            target_compile_definitions(gpioxt_${_test} PRIVATE _CRT_SECURE_NO_WARNINGS)
        else()
            target_compile_definitions(gpioxt_${_test} PRIVATE _GNU_SOURCE _DEFAULT_SOURCE)
        endif()
        add_test(NAME ${_test} COMMAND gpioxt_${_test})
    endforeach()
    if(GPIOXT_HAVE_LG)
        include(CheckSymbolExists)
        check_symbol_exists(GPIO_V2_GET_LINE_IOCTL "linux/gpio.h" GPX_KERNEL_HAS_V2)
        if(GPX_KERNEL_HAS_V2)
            add_executable(gpioxt_uapi tests/uapi_compat_test.c)
            target_include_directories(gpioxt_uapi PRIVATE src)
            add_test(NAME uapi COMMAND gpioxt_uapi)
        endif()
    endif()
endif()
