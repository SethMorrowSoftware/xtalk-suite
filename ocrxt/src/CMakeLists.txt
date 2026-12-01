cmake_minimum_required(VERSION 3.22)
project(ocrxt_shim LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# The shim's own build: the SECOND stage of ../CMakeLists.txt, which builds
# zlib, libpng, libjpeg-turbo, Leptonica and Tesseract into one prefix first
# and then configures this folder against it (CMAKE_PREFIX_PATH), so the
# shim finds Tesseract and everything under it through their own CMake
# packages instead of guessing each platform's library names. Configure the
# member's top folder, not this one.
# ---------------------------------------------------------------------------

set(OCRXT_OUTPUT_DIR "" CACHE PATH "Where the library is written (the top build's folder)")
set(OCRXT_SANITIZE "" CACHE STRING "'' or 'address': ASan + UBSan on the shim")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

# On Android the static libtesseract links cpu_features' ndk_compat, and
# Tesseract's package config does not look for it: found here first, so the
# target its link line names exists.
if(ANDROID)
    find_package(CpuFeaturesNdkCompat CONFIG REQUIRED)
endif()
find_package(Tesseract CONFIG REQUIRED)

add_library(ocrxt SHARED ocr_shim.cpp)
target_link_libraries(ocrxt PRIVATE Tesseract::libtesseract)
# The package names its library but not its headers: the prefix holds both
# tesseract/ and leptonica/.
target_include_directories(ocrxt SYSTEM PRIVATE ${Tesseract_INCLUDE_DIRS})
find_package(Threads REQUIRED)
target_link_libraries(ocrxt PRIVATE Threads::Threads)
if(ANDROID)
    target_link_libraries(ocrxt PRIVATE log)
endif()

set_target_properties(ocrxt PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    PREFIX ""
    OUTPUT_NAME "ocrxt")
if(OCRXT_OUTPUT_DIR)
    # One folder for every configuration (the `$<0:>` stops Visual
    # Studio's Release/ subfolder): the top build's tests find it there.
    set_target_properties(ocrxt PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${OCRXT_OUTPUT_DIR}/$<0:>"
        LIBRARY_OUTPUT_DIRECTORY "${OCRXT_OUTPUT_DIR}/$<0:>"
        ARCHIVE_OUTPUT_DIRECTORY "${OCRXT_OUTPUT_DIR}/$<0:>")
endif()

if(MSVC)
    target_compile_options(ocrxt PRIVATE /W3 /EHsc /utf-8)
    target_compile_definitions(ocrxt PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(ocrxt PRIVATE -Wall -Wextra)
endif()

if(OCRXT_SANITIZE STREQUAL "address")
    target_compile_options(ocrxt PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all
                                         -fno-omit-frame-pointer -g)
    target_link_options(ocrxt PRIVATE -fsanitize=address,undefined)
endif()

# Linux carries its C++ runtime inside the library (duckdbxt's rule): the
# engine that loads it is C, and a distribution's libstdc++ never has to be
# new enough. The version script keeps it private. Android's comes from the
# toolchain (ANDROID_STL=c++_static).
if(UNIX AND NOT APPLE AND NOT ANDROID AND NOT OCRXT_SANITIZE)
    target_link_options(ocrxt PRIVATE -static-libstdc++ -static-libgcc)
endif()

# Export ocx_* and nothing else: Tesseract's, Leptonica's and the image
# libraries' symbols stay inside. ocrxt.map for GNU ld, the same pattern
# for ld64; on Windows only LC_API functions carry dllexport.
set(_ocx_version_script "${CMAKE_CURRENT_SOURCE_DIR}/ocrxt.map")
if(APPLE)
    set(_ocx_exported "${CMAKE_CURRENT_BINARY_DIR}/ocrxt.exported_symbols")
    file(WRITE "${_ocx_exported}" "_ocx_*\n")
    target_link_options(ocrxt PRIVATE "-Wl,-exported_symbols_list,${_ocx_exported}" -Wl,-dead_strip)
elseif(UNIX)
    target_link_options(ocrxt PRIVATE "-Wl,--version-script=${_ocx_version_script}" -Wl,--gc-sections)
    set_target_properties(ocrxt PROPERTIES LINK_DEPENDS "${_ocx_version_script}")
endif()
