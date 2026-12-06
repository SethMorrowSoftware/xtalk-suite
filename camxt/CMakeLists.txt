cmake_minimum_required(VERSION 3.22)

# ---------------------------------------------------------------------------
# camxt - webcams for OpenXTalk (OXT) and the xTalk family, also compatible
# with LiveCode 9.6.3+. The C++ shim (src/cam_shim.cpp) over the vendored
# openpnp-capture (MIT, src/third_party/openpnp-capture) is built into ONE
# loadable library named "camxt":
#
#   camxt.so (Linux) / camxt.dylib (macOS) / camxt.dll (Windows)
#
# bundled inside the extension under src/code/<arch>-<platform>/, so the
# engine resolves the binding's "c:camxt>" foreign handlers through the
# revLibraryMapping.
#
# openpnp-capture reaches the cameras through each system's own interface:
# Video4Linux2 on Linux, DirectShow on Windows, AVFoundation on macOS. On
# Linux a camera's Motion-JPEG frames are decoded by libjpeg-turbo's
# TurboJPEG, built here from source at a pinned commit and linked in
# statically (openpnp-capture carries an old copy of it in linux/contrib;
# that copy is not vendored, and the pin is ocrxt's).
#
# -DCAMXT_SIMULATOR_ONLY=ON leaves openpnp-capture out: the library is then
# the simulated camera alone, on any platform with a C++ compiler.
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCAMXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --build-config Release --output-on-failure
# ---------------------------------------------------------------------------

if(APPLE)
    project(camxt LANGUAGES C CXX OBJCXX)
else()
    project(camxt LANGUAGES C CXX)
endif()

option(CAMXT_BUILD_TESTS "Build the camxt runtime tests" OFF)
option(CAMXT_SIMULATOR_ONLY "Leave openpnp-capture out: the simulated camera alone" OFF)
set(CAMXT_SANITIZE "" CACHE STRING "Sanitizer: '' or 'address' (ASan + UBSan, gcc or clang)")

# libjpeg-turbo 3.1.4.1: the commit ocrxt/CMakeLists.txt pins too.
set(CAMXT_LIBJPEG_COMMIT "9217719d3a58633923b096af4c1d50d304768a64")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The Windows library carries the C runtime (static CRT): a PC without the
# Visual C++ Redistributable loads it. Nothing it allocates is freed by the
# engine (text and bytes out are copied by the binding), so a private CRT is
# safe.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Hidden by default: only CMX_API symbols leave the library.
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_OBJCXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

if(CAMXT_SANITIZE STREQUAL "address")
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# The library, under its BARE name (no "lib"): the name the tree holds on
# every platform and, on Linux, the soname the engine's dlopen asks for.
# ---------------------------------------------------------------------------
add_library(camxt SHARED src/cam_shim.cpp)

set(_opc src/third_party/openpnp-capture)
if(NOT CAMXT_SIMULATOR_ONLY)
    # openpnp-capture, compiled as it is. It is a third party's: no warnings
    # asked of it. Its version string holds __DATE__, which would make two
    # builds of one source differ, so the date is pinned to nothing where
    # the compiler allows it.
    set(_opc_sources
        ${_opc}/common/libmain.cpp ${_opc}/common/context.cpp
        ${_opc}/common/logging.cpp ${_opc}/common/stream.cpp)
    if(WIN32)
        list(APPEND _opc_sources ${_opc}/win/platformcontext.cpp ${_opc}/win/platformstream.cpp)
    elseif(APPLE)
        list(APPEND _opc_sources ${_opc}/mac/platformcontext.mm ${_opc}/mac/platformstream.mm
            ${_opc}/mac/uvcctrl.mm)
    else()
        list(APPEND _opc_sources ${_opc}/linux/platformcontext.cpp ${_opc}/linux/platformstream.cpp
            ${_opc}/linux/mjpeghelper.cpp ${_opc}/linux/yuvconverters.cpp)
    endif()
    add_library(camxt_opc OBJECT ${_opc_sources})
    # openpnp-capture is C++11 code; it is built as it was written.
    set_target_properties(camxt_opc PROPERTIES CXX_STANDARD 11 OBJCXX_STANDARD 11)
    target_include_directories(camxt_opc PRIVATE ${_opc}/include src/opc_config)
    # OPENPNPCAPTURE_STATIC: its C entry points are not exported from our
    # library on Windows (only cmx_* is).
    target_compile_definitions(camxt_opc PRIVATE BUILD_OPENPNP_LIBRARY OPENPNPCAPTURE_STATIC
        __BUILDTYPE__="release")
    target_compile_definitions(camxt PRIVATE OPENPNPCAPTURE_STATIC)
    if(WIN32)
        target_compile_definitions(camxt_opc PRIVATE __PLATFORM__="Win" _CRT_SECURE_NO_WARNINGS)
        if(MSVC)
            target_compile_options(camxt_opc PRIVATE /W0)
        endif()
        target_link_libraries(camxt PRIVATE strmiids ole32 oleaut32 uuid)
    elseif(APPLE)
        target_compile_definitions(camxt_opc PRIVATE __PLATFORM__="OSX")
        target_compile_options(camxt_opc PRIVATE -w -Wno-builtin-macro-redefined -D__DATE__="")
        # The permission question (src/cam_mac.mm) is ours and is compiled
        # with the shim's warnings.
        target_sources(camxt PRIVATE src/cam_mac.mm)
        target_link_libraries(camxt PRIVATE
            "-framework AVFoundation" "-framework Foundation" "-framework CoreMedia"
            "-framework CoreVideo" "-framework Accelerate" "-framework IOKit")
    else()
        target_compile_definitions(camxt_opc PRIVATE __PLATFORM__="Linux")
        target_compile_options(camxt_opc PRIVATE -w -Wno-builtin-macro-redefined -D__DATE__="")
        # TurboJPEG, static, with no assembly (so no NASM, and one answer
        # on every processor), nothing installed and none of its programs.
        include(FetchContent)
        FetchContent_Declare(libjpeg
            GIT_REPOSITORY https://github.com/libjpeg-turbo/libjpeg-turbo.git
            GIT_TAG        ${CAMXT_LIBJPEG_COMMIT}
            GIT_SHALLOW    FALSE)
        FetchContent_GetProperties(libjpeg)
        if(NOT libjpeg_POPULATED)
            FetchContent_Populate(libjpeg)
        endif()
        include(ExternalProject)
        set(_jpeg_prefix "${CMAKE_CURRENT_BINARY_DIR}/libjpeg-install")
        set(_jpeg_lib "${_jpeg_prefix}/lib/libturbojpeg.a")
        set(_jpeg_flags "-fPIC -fvisibility=hidden")
        if(CAMXT_SANITIZE STREQUAL "address")
            set(_jpeg_flags "${_jpeg_flags} -fsanitize=address,undefined -fno-omit-frame-pointer -g")
        endif()
        if(CMAKE_C_FLAGS)
            set(_jpeg_flags "${_jpeg_flags} ${CMAKE_C_FLAGS}")
        endif()
        ExternalProject_Add(libjpeg_build
            SOURCE_DIR "${libjpeg_SOURCE_DIR}"
            CMAKE_ARGS
                -DCMAKE_BUILD_TYPE=Release
                -DCMAKE_INSTALL_PREFIX=${_jpeg_prefix}
                -DCMAKE_INSTALL_LIBDIR=lib
                -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
                "-DCMAKE_C_FLAGS=${_jpeg_flags}"
                -DCMAKE_POSITION_INDEPENDENT_CODE=ON
                -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_TURBOJPEG=ON
                -DWITH_SIMD=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF -DWITH_FUZZ=OFF
            BUILD_BYPRODUCTS "${_jpeg_lib}")
        add_dependencies(camxt_opc libjpeg_build)
        file(MAKE_DIRECTORY "${_jpeg_prefix}/include")
        target_include_directories(camxt_opc SYSTEM PRIVATE "${_jpeg_prefix}/include")
        add_dependencies(camxt libjpeg_build)
        target_link_libraries(camxt PRIVATE "${_jpeg_lib}")
        find_package(Threads REQUIRED)
        target_link_libraries(camxt PRIVATE Threads::Threads)
    endif()
    target_sources(camxt PRIVATE $<TARGET_OBJECTS:camxt_opc>)
    target_include_directories(camxt SYSTEM PRIVATE ${_opc}/include)
    target_compile_definitions(camxt PRIVATE CMX_HAVE_OPENPNP=1)
endif()

set_target_properties(camxt PROPERTIES
    OUTPUT_NAME "camxt"
    PREFIX "")

if(MSVC)
    target_compile_options(camxt PRIVATE /W3 /EHsc)
    target_compile_definitions(camxt PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(camxt PRIVATE -Wall -Wextra)
endif()

# Export cmx_* and nothing else (src/camxt.map says why). The map is the one
# source for GNU ld and, by the pattern below, for ld64.
set(_cmx_version_script "${CMAKE_CURRENT_SOURCE_DIR}/src/camxt.map")
if(APPLE)
    set(_cmx_exported "${CMAKE_CURRENT_BINARY_DIR}/camxt.exported_symbols")
    file(WRITE "${_cmx_exported}" "_cmx_*\n")
    target_link_options(camxt PRIVATE "-Wl,-exported_symbols_list,${_cmx_exported}")
elseif(UNIX)
    include(CheckLinkerFlag)
    check_linker_flag(CXX "-Wl,--version-script=${_cmx_version_script}" CMX_HAVE_VERSION_SCRIPT)
    if(CMX_HAVE_VERSION_SCRIPT)
        target_link_options(camxt PRIVATE "-Wl,--version-script=${_cmx_version_script}")
        set_target_properties(camxt PROPERTIES LINK_DEPENDS "${_cmx_version_script}")
    endif()
    # The C++ runtime goes inside (the family's rule for a C++ shim: the
    # engine's own libstdc++ may be older than the builder's).
    if(NOT CAMXT_SANITIZE STREQUAL "address")
        target_link_options(camxt PRIVATE -static-libstdc++ -static-libgcc)
    endif()
endif()

# ---------------------------------------------------------------------------
# The runtime tests link the built library and call it through the same C
# entry points the binding uses.
#   smoke   every export on the simulated camera: frames, both layouts,
#           mirror and flip, settings, fed pictures, handles and every
#           refusal; then every REAL camera the machine has (none is not a
#           failure; CAMXT_TEST_REQUIRE_CAMERA=1 makes it one)
#   fuzz    random calls with random arguments; must end without a crash or
#           a leak
# ---------------------------------------------------------------------------
if(CAMXT_BUILD_TESTS)
    enable_testing()
    foreach(_test smoke fuzz)
        add_executable(camxt_${_test} tests/${_test}_test.c)
        set_target_properties(camxt_${_test} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
        target_link_libraries(camxt_${_test} PRIVATE camxt)
        if(MSVC)
            target_compile_definitions(camxt_${_test} PRIVATE _CRT_SECURE_NO_WARNINGS)
        else()
            target_compile_definitions(camxt_${_test} PRIVATE _GNU_SOURCE _DEFAULT_SOURCE)
        endif()
        add_test(NAME ${_test} COMMAND camxt_${_test})
    endforeach()
endif()
