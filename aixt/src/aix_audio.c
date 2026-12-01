/*
 * aix_audio.c - a recording as 16 kHz mono float, the sound whisper.cpp
 * hears, by miniaudio's decoders (WAV, MP3 and FLAC; miniaudio is the copy
 * llama.cpp vendors, so it comes with the pinned llama.cpp source).
 *
 * Only the decoders and the resampler are compiled: no device, no engine,
 * no thread of miniaudio's own.
 */
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DEVICE_IO
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_GENERATION
#define MA_NO_THREADING
#define MA_API static
#include "miniaudio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#include <wchar.h>
/* A UTF-8 name as Windows' wide one: fopen and miniaudio's narrow
 * ma_decoder_init_file read a name in the ANSI code page, so a recording in
 * a folder named in another language would not open. NULL if it will not
 * convert (free the result). */
static wchar_t *aix_wide(const char *utf8) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, NULL, 0);
    wchar_t *w;
    if (n <= 0) return NULL;
    w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (w == NULL) return NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, w, n) != n) {
        free(w);
        return NULL;
    }
    return w;
}
#endif

#if defined(_WIN32)
#define AIX_HIDDEN
#else
#define AIX_HIDDEN __attribute__((visibility("hidden")))
#endif

/* Decode path into a new array of samples (free it with aix_audio_free).
 * 0 on success; otherwise why says what went wrong. */
AIX_HIDDEN int aix_audio_decode_16k(const char *path, float **samples, size_t *count, char *why, size_t why_size) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 1, 16000);
    ma_decoder dec;
    float *buf = NULL;
    size_t cap = 0, n = 0;
    ma_result r;
    *samples = NULL;
    *count = 0;
    if (path == NULL || *path == 0) {
        snprintf(why, why_size, "no recording was given");
        return -1;
    }
#if defined(_WIN32)
    {
        wchar_t *wpath = aix_wide(path);
        FILE *f = wpath ? _wfopen(wpath, L"rb") : NULL;
        if (f == NULL) {
            free(wpath);
            snprintf(why, why_size, "there is no file at %s", path);
            return -1;
        }
        fclose(f);
        r = ma_decoder_init_file_w(wpath, &cfg, &dec);
        free(wpath);
    }
#else
    {
        FILE *f = fopen(path, "rb");
        if (f == NULL) {
            snprintf(why, why_size, "there is no file at %s", path);
            return -1;
        }
        fclose(f);
    }
    r = ma_decoder_init_file(path, &cfg, &dec);
#endif
    if (r != MA_SUCCESS) {
        snprintf(why, why_size, "the recording is not a WAV, MP3 or FLAC file this can read (%s)", ma_result_description(r));
        return -1;
    }
    for (;;) {
        ma_uint64 got = 0;
        if (cap - n < 16000) {
            size_t ncap = cap ? cap * 2 : 16000 * 30;
            /* Four hours at 16 kHz: far past any meeting, and well inside
             * memory (about a gigabyte of floats). */
            if (ncap > (size_t)16000 * 3600 * 4) {
                if (cap - n == 0) {
                    free(buf);
                    ma_decoder_uninit(&dec);
                    snprintf(why, why_size, "the recording is longer than four hours: split it");
                    return -1;
                }
                ncap = (size_t)16000 * 3600 * 4;
            }
            float *nb = (float *)realloc(buf, ncap * sizeof(float));
            if (nb == NULL) {
                free(buf);
                ma_decoder_uninit(&dec);
                snprintf(why, why_size, "out of memory");
                return -1;
            }
            buf = nb;
            cap = ncap;
        }
        r = ma_decoder_read_pcm_frames(&dec, buf + n, (ma_uint64)(cap - n), &got);
        n += (size_t)got;
        if (r == MA_AT_END || got == 0) break;
        if (r != MA_SUCCESS) {
            free(buf);
            ma_decoder_uninit(&dec);
            snprintf(why, why_size, "the recording could not be read to its end (%s)", ma_result_description(r));
            return -1;
        }
    }
    ma_decoder_uninit(&dec);
    *samples = buf;
    *count = n;
    return 0;
}

AIX_HIDDEN void aix_audio_free(float *samples) { free(samples); }
