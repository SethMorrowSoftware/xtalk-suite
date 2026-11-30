/*
 * aix_whisper_extras.cpp - whisper.cpp's ANEForge entry points, as stubs.
 *
 * whisper.cpp 1.9.6 can run its audio encoder on Apple's Neural Engine
 * through ANEForge (src/aneforge/whisper-aneforge.cpp): when the variable
 * ANEFORGE_ENCODER is set, it dlopens the library the variable
 * ANEFORGE_DYLIB names. In a library that an engine loads, that is code
 * nobody shipped running inside a stack's process because of a setting of
 * the environment. aixt compiles this file in its place: the three entry
 * points are the stubs whisper.cpp itself builds on every platform but
 * Apple arm64, so whisper.cpp's encoder is always its own ggml one.
 */
#include "aneforge/whisper-aneforge.h"

struct whisper_aneforge_context {
    int unused;
};

struct whisper_aneforge_context *whisper_aneforge_init(const char *) { return nullptr; }

void whisper_aneforge_encode(struct whisper_aneforge_context *, int64_t, int64_t, const float *, float *) {}

void whisper_aneforge_free(struct whisper_aneforge_context *) {}
