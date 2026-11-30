cmake_minimum_required(VERSION 3.22)
project(aixt LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# aixt - local AI for OpenXTalk (OXT) and the xTalk family, also compatible
# with LiveCode 9.6.3+: language models through llama.cpp and speech to text
# through whisper.cpp, on the computer itself, with no service and no key.
# This builds the C++ shim (src/aix_shim.cpp), miniaudio's decoders
# (src/aix_audio.c), whisper.cpp and llama.cpp's ggml into ONE loadable
# library named "aixt". barcodext/CMakeLists.txt is this file's ancestor.
#
# CPU only, on purpose. A GPU backend (Metal, CUDA, Vulkan) is a second
# library or a framework per platform, and a driver the engine's process
# would then depend on; the CPU build is one file that loads everywhere the
# engine does. docs/building.md says what that costs in speed.
# ---------------------------------------------------------------------------

option(AIXT_BUILD_TESTS "Build the aixt runtime tests" OFF)
set(AIXT_SANITIZE "" CACHE STRING "Sanitizer: '' or 'address' (ASan + UBSan, gcc or clang)")

# llama.cpp, ggml and whisper.cpp build as static libraries linked into our
# shared library, so every object must be position-independent (box2dxt's
# lesson: the manylinux toolchain does not default to PIE).
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The Windows libraries carry the C and C++ runtimes (static CRT, as
# curlxt's and barcodext's do), so a PC without the Visual C++
# Redistributable loads them.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(AIXT_SANITIZE STREQUAL "address")
    # Applies to llama.cpp, ggml and whisper.cpp too (the options precede
    # their targets): a bad read inside them that the shim caused is
    # reported, not just the shim's.
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

# ---------------------------------------------------------------------------
# The two sources, each pinned to the COMMIT of a release tag. The fetch is
# shallow, by tag (a full clone of llama.cpp is most of a gigabyte), and the
# commit the tag gave is then CHECKED below: a tag can be moved, a commit id
# cannot, so a moved tag stops the build rather than building something else.
# Bump a tag and its commit together, then rebuild every platform (suite rule
# 5) and re-run the tests: tests/smoke_test.c asserts the versions the
# library reports. -DFETCHCONTENT_SOURCE_DIR_LLAMA=<checkout> and
# -DFETCHCONTENT_SOURCE_DIR_WHISPER=<checkout> build from local copies with
# no network (the commit check still applies).
#
# The licences were read at these commits: llama.cpp MIT, ggml (inside it)
# MIT, whisper.cpp MIT, miniaudio (vendored in llama.cpp) public domain or
# MIT-0; every text carried in LICENSE.
# ---------------------------------------------------------------------------
set(AIXT_LLAMA_TAG "b12868")
set(AIXT_LLAMA_COMMIT "3e23348afe000eb584a1536f2ee07edb01b01a26")
set(AIXT_WHISPER_TAG "v1.9.6")
set(AIXT_WHISPER_VERSION "1.9.6")
set(AIXT_WHISPER_COMMIT "96ec4d9823e9d0211944172da35f9f29134af990")

include(FetchContent)
FetchContent_Declare(
    llama
    GIT_REPOSITORY https://github.com/ggml-org/llama.cpp.git
    GIT_TAG        ${AIXT_LLAMA_TAG}
    GIT_SHALLOW    TRUE
)
# whisper.cpp's own CMake is NOT run: it would build a second ggml beside
# llama.cpp's and its examples. Its library is two files, compiled below
# against llama.cpp's ggml (the one ggml in the library). SOURCE_SUBDIR
# names a folder with no CMakeLists.txt, which makes FetchContent fetch and
# add nothing.
FetchContent_Declare(
    whisper
    GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git
    GIT_TAG        ${AIXT_WHISPER_TAG}
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  aixt-fetch-only
)

# ---- llama.cpp and ggml: the library alone, for every CPU of its kind ----
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
foreach(_aix_off LLAMA_BUILD_TESTS LLAMA_BUILD_TOOLS LLAMA_BUILD_EXAMPLES LLAMA_BUILD_SERVER
                 LLAMA_BUILD_APP LLAMA_BUILD_COMMON LLAMA_BUILD_UI LLAMA_USE_PREBUILT_UI
                 LLAMA_CONNECT LLAMA_OPENSSL LLAMA_CURL LLAMA_TOOLS_INSTALL LLAMA_TESTS_INSTALL
                 LLAMA_ALL_WARNINGS LLAMA_BUILD_MTMD
                 GGML_BACKEND_DL GGML_CPU_ALL_VARIANTS GGML_METAL GGML_BLAS GGML_CUDA GGML_VULKAN
                 GGML_OPENCL GGML_SYCL GGML_HIP GGML_RPC GGML_OPENMP GGML_CCACHE GGML_BUILD_TESTS
                 GGML_BUILD_EXAMPLES GGML_NATIVE GGML_AVX GGML_AVX2 GGML_AVX_VNNI GGML_AVX512
                 GGML_AVX512_VBMI GGML_AVX512_VNNI GGML_AVX512_BF16 GGML_FMA GGML_F16C GGML_BMI2
                 GGML_AMX_TILE GGML_AMX_INT8 GGML_AMX_BF16)
    set(${_aix_off} OFF CACHE BOOL "" FORCE)
endforeach()
# GGML_NATIVE OFF is what makes a library that loads on any computer of its
# kind: a native build uses every instruction of the machine that BUILT it,
# and the engine would die on an older processor the moment a model ran.
# The x86 floor is SSE4.2 (every 64-bit x86 processor since 2008; Windows 11
# itself requires it). AVX2 would be about twice as fast where it exists, and
# ggml chooses CPU variants only by loading separate libraries, which one
# library cannot (docs/building.md, and the work plan's AVX2 row).
set(GGML_SSE42 ON CACHE BOOL "" FORCE)
# OpenMP is off: it would make the library depend on libgomp (Linux) or
# vcomp140.dll (Windows), neither of which an engine carries; ggml then uses
# its own thread pool.
# On a Mac's arm64 slice every Apple processor has the dot-product and
# half-precision instructions (armv8.2-a and later, the M1 included); Linux
# arm64 stays at the armv8-a floor, so a Raspberry Pi 4 loads it.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    set(GGML_CPU_ARM_ARCH "armv8.2-a+dotprod+fp16" CACHE STRING "" FORCE)
endif()
if(APPLE AND CMAKE_OSX_ARCHITECTURES MATCHES ";")
    # ggml chooses its SIMD code by ONE architecture: a two-slice build in
    # one pass would compile neither slice's. Build each slice, then lipo
    # (the suite's release-binaries.yml mac-lipo job does).
    message(FATAL_ERROR "aixt: build one macOS architecture at a time (CMAKE_OSX_ARCHITECTURES=arm64 or x86_64) and lipo the two")
endif()

FetchContent_MakeAvailable(llama whisper)

# The commit check, for both sources.
foreach(_aix_dep llama whisper)
    string(TOUPPER "${_aix_dep}" _aix_up)
    execute_process(COMMAND git rev-parse HEAD
                    WORKING_DIRECTORY "${${_aix_dep}_SOURCE_DIR}"
                    OUTPUT_VARIABLE _aix_head OUTPUT_STRIP_TRAILING_WHITESPACE
                    RESULT_VARIABLE _aix_rc ERROR_QUIET)
    if(NOT _aix_rc EQUAL 0 OR NOT _aix_head STREQUAL "${AIXT_${_aix_up}_COMMIT}")
        message(FATAL_ERROR "aixt: ${_aix_dep} is at '${_aix_head}', pinned ${AIXT_${_aix_up}_COMMIT} "
                            "(${AIXT_${_aix_up}_TAG}): has the tag moved?")
    endif()
endforeach()

foreach(_aix_target llama ggml ggml-base ggml-cpu)
    if(NOT TARGET ${_aix_target})
        message(FATAL_ERROR "aixt: llama.cpp's build made no '${_aix_target}' target: has its CMake changed at the pinned commit?")
    endif()
    # Pinned to a known-good commit, so an upstream warning on a newer
    # compiler must never fail this build.
    set_target_properties(${_aix_target} PROPERTIES COMPILE_WARNING_AS_ERROR OFF)
endforeach()

# ---- whisper.cpp: its library's one source, on llama.cpp's ggml ----------
# whisper.cpp's ANEForge encoder (src/aneforge/) dlopens a library named by
# an environment variable on Apple arm64; src/aix_whisper_extras.cpp gives
# its three entry points as the stubs whisper.cpp itself builds everywhere
# else, so no build of aixt loads a library it did not ship.
add_library(aixt_whisper STATIC
    "${whisper_SOURCE_DIR}/src/whisper.cpp"
    src/aix_whisper_extras.cpp)
target_include_directories(aixt_whisper SYSTEM PUBLIC "${whisper_SOURCE_DIR}/include")
target_include_directories(aixt_whisper PRIVATE "${whisper_SOURCE_DIR}/src")
target_compile_definitions(aixt_whisper PRIVATE "WHISPER_VERSION=\"${AIXT_WHISPER_VERSION}\"")
if(MSVC)
    target_compile_definitions(aixt_whisper PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    target_compile_options(aixt_whisper PRIVATE /utf-8)
endif()
target_link_libraries(aixt_whisper PUBLIC ggml)

# ---------------------------------------------------------------------------
# The shim, the audio decoders, llama.cpp and whisper.cpp, linked into a
# single shared library under its BARE name: aixt.so (Linux), aixt.dylib
# (macOS), aixt.dll (Windows). The bare name is the one the tree holds on
# every platform and, on Linux, the soname the engine's dlopen asks for. The
# LCB bind string "c:aixt>..." resolves to it.
# ---------------------------------------------------------------------------
add_library(aixt SHARED src/aix_shim.cpp src/aix_audio.c)
target_link_libraries(aixt PRIVATE llama aixt_whisper)
# miniaudio is the copy llama.cpp vendors; the headers of both sources are a
# third party's, so -isystem keeps -Wall -Wextra about our own code.
target_include_directories(aixt SYSTEM PRIVATE "${llama_SOURCE_DIR}/vendor/miniaudio")
target_compile_definitions(aixt PRIVATE "AIX_LLAMA_TAG=\"${AIXT_LLAMA_TAG}\"")
set_target_properties(aixt PROPERTIES
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden    # export only the AIX_API shim symbols
    VISIBILITY_INLINES_HIDDEN ON
    PREFIX ""
    OUTPUT_NAME "aixt"
)
if(MSVC)
    target_compile_options(aixt PRIVATE /W3 /EHsc /utf-8)
    target_compile_definitions(aixt PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(aixt PRIVATE -Wall -Wextra)
endif()

# Linux carries its C++ runtime inside the library (torrentxt's "dominant
# portability win"): the engine that loads it is C, so no other C++ runtime
# is in the process to disagree with, and a distribution's libstdc++ never
# has to be new enough. The version script below keeps that runtime private.
# Not under the sanitizer, whose runtime interposes on the C++ one.
if(UNIX AND NOT APPLE AND NOT ANDROID AND NOT AIXT_SANITIZE)
    target_link_options(aixt PRIVATE -static-libstdc++ -static-libgcc)
endif()

# Export aix_* and nothing else (src/aixt.map says why). The map is the one
# source for GNU ld and, by the pattern below, for ld64. On Windows only
# AIX_API functions carry dllexport (ggml's and llama's static builds declare
# none), so the DLL's table is the same list.
set(_aix_version_script "${CMAKE_CURRENT_SOURCE_DIR}/src/aixt.map")
if(APPLE)
    set(_aix_exported "${CMAKE_CURRENT_BINARY_DIR}/aixt.exported_symbols")
    file(WRITE "${_aix_exported}" "_aix_*\n")
    target_link_options(aixt PRIVATE "-Wl,-exported_symbols_list,${_aix_exported}")
elseif(UNIX)
    include(CheckLinkerFlag)
    check_linker_flag(CXX "-Wl,--version-script=${_aix_version_script}" AIX_HAVE_VERSION_SCRIPT)
    if(AIX_HAVE_VERSION_SCRIPT)
        target_link_options(aixt PRIVATE "-Wl,--version-script=${_aix_version_script}")
        set_target_properties(aixt PROPERTIES LINK_DEPENDS "${_aix_version_script}")
    endif()
endif()

# ---------------------------------------------------------------------------
# The runtime tests. Both link the built library and call it through the
# same C entry points the binding uses, over the tiny model
# tests/fixtures/tiny.gguf (made by tools/build-test-model.py: random weights,
# so its words are nonsense, but every call is real) and whisper.cpp's own
# test model and recording when the source has them.
#   smoke   every export: load, generate, stream, cancel, embed, chat,
#           transcribe, and every refusal
#   fuzz    random calls in random order with random arguments
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DAIXT_BUILD_TESTS=ON
#   cmake --build build --config Release
#   ctest --test-dir build --output-on-failure
# A real model is tested where AIXT_REAL_MODEL, AIXT_REAL_SPEECH and
# AIXT_REAL_AUDIO name files (native-aixt.yml downloads them, pinned).
# ---------------------------------------------------------------------------
if(AIXT_BUILD_TESTS)
    enable_testing()
    foreach(_aix_test smoke fuzz)
        add_executable(aixt_${_aix_test} tests/${_aix_test}_test.c)
        set_target_properties(aixt_${_aix_test} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
        target_compile_definitions(aixt_${_aix_test} PRIVATE
            "AIX_EXPECT_LLAMA=\"${AIXT_LLAMA_TAG}\""
            "AIX_EXPECT_WHISPER=\"${AIXT_WHISPER_VERSION}\""
            "AIX_TEST_MODEL=\"${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/tiny.gguf\""
            "AIX_TEST_SPEECH=\"${whisper_SOURCE_DIR}/models/for-tests-ggml-tiny.bin\""
            "AIX_TEST_AUDIO=\"${whisper_SOURCE_DIR}/samples/jfk.wav\""
            "AIX_TEST_DIR=\"${CMAKE_CURRENT_BINARY_DIR}\"")
        target_link_libraries(aixt_${_aix_test} PRIVATE aixt)
        if(MSVC)
            target_compile_definitions(aixt_${_aix_test} PRIVATE _CRT_SECURE_NO_WARNINGS)
        else()
            target_link_libraries(aixt_${_aix_test} PRIVATE m)
        endif()
        add_test(NAME ${_aix_test} COMMAND aixt_${_aix_test})
    endforeach()
endif()
