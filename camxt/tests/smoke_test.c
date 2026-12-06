/*
 * smoke_test.c - the runtime test of the camxt shim.
 *
 * Links against the camxt library and drives it through the same C entry
 * points the LCB binding calls. Nearly all of it runs on the SIMULATED
 * CAMERA, which is the same handle table, the same argument checks and the
 * same picture code (layouts, mirror, flip, shrink) as a real camera, with
 * this file moving its clock. So it gives the same answer on a laptop, in
 * a container and on a CI runner with no camera. It proves what a compile
 * cannot: that a frame arrives when the clock says so and only the newest
 * can be grabbed, that every pixel of the test picture is where the
 * documentation says in each of the four layouts, that mirror, flip and
 * shrink do to the pixels what they say, that a setting changes the
 * picture, that a fed picture comes back whole, that every bad argument is
 * refused with a sentence, and that a stale handle is harmless.
 *
 * The last section meets every REAL camera the machine has: its name, its
 * formats, one opened near 640 by 480 and a frame read. A machine with no
 * camera is not a failure unless the environment says it should have one:
 *   CAMXT_TEST_REQUIRE_CAMERA=1   no camera, or no frame from the first
 *                                 one within ten seconds, FAILS
 * (tests/kernel-cam.sh sets it after loading the kernel's own test camera.)
 *
 * EVERY export of src/cam_shim.cpp is called here:
 * tools/check-shim-coverage.py refuses an export this file never calls.
 *
 * Enable with -DCAMXT_BUILD_TESTS=ON, then run `ctest` (or the binary).
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #include <windows.h>
    static void sleep_ms(int ms) { Sleep((DWORD)ms); }
#else
    #include <time.h>
    static void sleep_ms(int ms)
    {
        struct timespec t;
        t.tv_sec = ms / 1000;
        t.tv_nsec = (long)(ms % 1000) * 1000000L;
        nanosleep(&t, NULL);
    }
#endif

#include "cmx_exports.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(condition) \
    do { \
        g_checks++; \
        if (!(condition)) { \
            g_failures++; \
            printf("FAIL line %d: %s   (last error: %s)\n", __LINE__, #condition, cmx_last_error()); \
        } \
    } while (0)

/* A refusal: the call's "no" value, and a sentence saying why. */
#define REFUSED(call, no) \
    do { \
        CHECK((call) == (no)); \
        CHECK(strlen(cmx_last_error()) > 0); \
    } while (0)

#define W 64
#define H 48

/* The test picture, written again from the words in docs/getting-started.md
 * (not copied from the shim): eight bars over the top three quarters, a
 * grey ramp under them, an orange block an eighth of the height that
 * starts four pixels further right each frame. */
static void expect_pixel(int w, int h, long frame, int x, int y, int *r, int *g, int *b)
{
    static const int bars[8][3] = {
        {255, 255, 255}, {255, 255, 0}, {0, 255, 255}, {0, 255, 0},
        {255, 0, 255}, {255, 0, 0}, {0, 0, 255}, {0, 0, 0}};
    int side = h / 8 < 2 ? 2 : h / 8;
    int top = h / 2 - side / 2;
    int left = (int)((frame * 4) % w);
    int dx = (x - left + w) % w;
    if (y >= top && y < top + side && dx < side) {
        *r = 255; *g = 128; *b = 0;
    } else if (y < h * 3 / 4) {
        int bar = x * 8 / w;
        *r = bars[bar][0]; *g = bars[bar][1]; *b = bars[bar][2];
    } else {
        *r = *g = *b = x * 255 / (w - 1);
    }
}

static int clamp(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

/* Does the frame held by cam, as RGB, equal the test picture of that frame
 * number, with brightness added, mirrored and flipped as told? */
static int rgb_matches(int cam, int w, int h, long frame, int brightness, int mirror, int flip)
{
    const unsigned char *p = cmx_frame(cam, 2);
    if (cmx_bytes() != w * h * 3) return 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int r, g, b;
            expect_pixel(w, h, frame, mirror ? w - 1 - x : x, flip ? h - 1 - y : y, &r, &g, &b);
            const unsigned char *q = p + (y * w + x) * 3;
            if (q[0] != clamp(r + brightness) || q[1] != clamp(g + brightness) || q[2] != clamp(b + brightness)) {
                printf("  pixel %d,%d of frame %ld: got %d,%d,%d want %d,%d,%d\n", x, y, frame, q[0], q[1], q[2],
                       clamp(r + brightness), clamp(g + brightness), clamp(b + brightness));
                return 0;
            }
        }
    return 1;
}

static void test_library(void)
{
    CHECK(cmx_abi_version() == 1);
    const char *v = cmx_version();
    CHECK(strncmp(v, "camxt ABI 1; ", 13) == 0);
    CHECK(cmx_bytes() == (int)strlen(v));
    CHECK(cmx_text_length(v) == (int)strlen(v));
    CHECK(cmx_text_length(NULL) == 0 && cmx_text_length("") == 0);
    if (cmx_has_cameras()) CHECK(strstr(v, "openpnp-capture 0.0.30") != NULL);
    else CHECK(strstr(v, "simulated camera only") != NULL);
    printf("NOTE %s\n", v);
    CHECK(cmx_has_cameras() == 0 || cmx_has_cameras() == 1);
    CHECK(cmx_set_log_level(0) == 1);
    CHECK(strlen(cmx_last_error()) == 0);
    REFUSED(cmx_set_log_level(-1), 0);
    REFUSED(cmx_set_log_level(9), 0);
    int permission = cmx_permission();
    CHECK(permission >= 0 && permission <= 4);
#if !defined(__APPLE__)
    CHECK(permission == 0);
#endif
    printf("NOTE permission %d\n", permission);
}

static void test_no_such_camera(void)
{
    int n = cmx_device_count();
    CHECK(n >= 0);
    if (!cmx_has_cameras()) CHECK(n == 0);
    CHECK(strlen(cmx_device_name(0)) == 0);
    CHECK(strlen(cmx_last_error()) > 0);
    CHECK(strlen(cmx_device_name(n + 1)) == 0);
    CHECK(strlen(cmx_last_error()) > 0);
    CHECK(strlen(cmx_device_id(-3)) == 0);
    CHECK(strlen(cmx_last_error()) > 0);
    REFUSED(cmx_format_count(0), 0);
    REFUSED(cmx_format_count(n + 1), 0);
    REFUSED(cmx_format_number(n + 1, 1, 1), 0);
    REFUSED(cmx_format_number(1, 1, 0), 0);
    REFUSED(cmx_format_number(1, 1, 5), 0);
    CHECK(strlen(cmx_format_code(n + 1, 1)) == 0);
    CHECK(strlen(cmx_last_error()) > 0);
    REFUSED(cmx_format_find(n + 1, 640, 480, 0), 0);
    REFUSED(cmx_format_find(1, 0, 480, 0), 0);
    REFUSED(cmx_format_find(1, 640, -1, 0), 0);
    REFUSED(cmx_format_find(1, 640, 480, -1), 0);
    REFUSED(cmx_open(0, 1), 0);
    REFUSED(cmx_open(n + 1, 1), 0);
    if (n > 0) REFUSED(cmx_open(1, 0), 0);
    CHECK(cmx_refresh() == cmx_device_count());
    CHECK(cmx_open_count() == 0);
}

static void test_frames(void)
{
    REFUSED(cmx_open_sim(1, 48, 30, 0), 0);
    REFUSED(cmx_open_sim(64, 1, 30, 0), 0);
    REFUSED(cmx_open_sim(8193, 48, 30, 0), 0);
    REFUSED(cmx_open_sim(64, 8193, 30, 0), 0);
    REFUSED(cmx_open_sim(64, 48, 0, 0), 0);
    REFUSED(cmx_open_sim(64, 48, 241, 0), 0);
    CHECK(cmx_open_count() == 0);

    int cam = cmx_open_sim(W, H, 30, 0);
    CHECK(cam > 0);
    CHECK(cmx_is_valid(cam) == 1);
    CHECK(cmx_is_sim(cam) == 1);
    CHECK(cmx_open_count() == 1);
    CHECK(cmx_number(cam, 1) == W);
    CHECK(cmx_number(cam, 2) == H);
    CHECK(cmx_number(cam, 3) == 30);
    CHECK(cmx_number(cam, 4) == W);
    CHECK(cmx_number(cam, 5) == H);
    CHECK(cmx_number(cam, 6) == 0);
    CHECK(cmx_number(cam, 7) == 1);
    REFUSED(cmx_number(cam, 0), 0);
    REFUSED(cmx_number(cam, 8), 0);

    /* Before the clock moves there is no frame. */
    CHECK(cmx_has_frame(cam) == 0);
    CHECK(cmx_grab(cam) == 0);
    CHECK(cmx_frame(cam, 2) != NULL);
    CHECK(cmx_bytes() == 0);
    CHECK(strlen(cmx_last_error()) > 0);
    CHECK(cmx_frame_count(cam, 1) == 0.0);
    CHECK(cmx_frame_count(cam, 2) == 0.0);
    REFUSED(cmx_frame_count(cam, 3) != 0.0, 0);

    /* 30 frames a second: 33 ms is not yet a frame, 34 is. */
    CHECK(cmx_sim_advance(cam, 33.0) == 0);
    CHECK(cmx_has_frame(cam) == 0);
    CHECK(cmx_sim_advance(cam, 1.0) == 1);
    CHECK(cmx_has_frame(cam) == 1);
    CHECK(cmx_has_frame(cam) == 1); /* asking does not take it */
    CHECK(cmx_grab(cam) == 1);
    CHECK(cmx_has_frame(cam) == 0);
    CHECK(cmx_grab(cam) == 0);      /* nothing new: the held frame stays */
    CHECK(cmx_frame_count(cam, 1) == 1.0);
    CHECK(cmx_frame_count(cam, 2) == 1.0);
    CHECK(rgb_matches(cam, W, H, 1, 0, 0, 0));

    /* The four layouts of that one frame. */
    {
        int r, g, b, ok = 1;
        const unsigned char *p = cmx_frame(cam, 1);
        CHECK(cmx_bytes() == W * H * 4);
        for (int i = 0; i < W * H && ok; i++) {
            expect_pixel(W, H, 1, i % W, i / W, &r, &g, &b);
            ok = p[i * 4] == 0 && p[i * 4 + 1] == r && p[i * 4 + 2] == g && p[i * 4 + 3] == b;
        }
        CHECK(ok);
        p = cmx_frame(cam, 3);
        CHECK(cmx_bytes() == W * H * 4);
        for (int i = 0; i < W * H && ok; i++) {
            expect_pixel(W, H, 1, i % W, i / W, &r, &g, &b);
            ok = p[i * 4] == r && p[i * 4 + 1] == g && p[i * 4 + 2] == b && p[i * 4 + 3] == 255;
        }
        CHECK(ok);
        p = cmx_frame(cam, 4);
        CHECK(cmx_bytes() == W * H);
        for (int i = 0; i < W * H && ok; i++) {
            expect_pixel(W, H, 1, i % W, i / W, &r, &g, &b);
            ok = p[i] == (r * 299 + g * 587 + b * 114 + 500) / 1000;
        }
        CHECK(ok);
        /* known pixels, by hand: the first bar is white, the last black,
         * the block is orange at x 4..9 on the middle rows, the ramp ends
         * white */
        p = cmx_frame(cam, 2);
        CHECK(p[0] == 255 && p[1] == 255 && p[2] == 255);
        CHECK(p[(W - 1) * 3] == 0 && p[(W - 1) * 3 + 1] == 0 && p[(W - 1) * 3 + 2] == 0);
        CHECK(p[(24 * W + 4) * 3] == 255 && p[(24 * W + 4) * 3 + 1] == 128 && p[(24 * W + 4) * 3 + 2] == 0);
        CHECK(p[(24 * W + 9) * 3 + 1] == 128);
        CHECK(p[(24 * W + 10) * 3 + 1] == 255); /* past the block: the yellow bar */
        CHECK(p[((H - 1) * W) * 3] == 0);
        CHECK(p[((H - 1) * W + W - 1) * 3] == 255);
        REFUSED(cmx_frame(cam, 0) != NULL && cmx_bytes() != 0, 0);
        REFUSED(cmx_frame(cam, 5) != NULL && cmx_bytes() != 0, 0);
    }

    /* A second of clock is 30 frames; only the newest is there to grab. */
    CHECK(cmx_sim_advance(cam, 1000.0) == 30);
    CHECK(cmx_grab(cam) == 1);
    CHECK(cmx_grab(cam) == 0);
    CHECK(cmx_frame_count(cam, 1) == 2.0);
    CHECK(cmx_frame_count(cam, 2) == 31.0);
    CHECK(rgb_matches(cam, W, H, 31, 0, 0, 0));
    {
        /* frame 31's block starts at 31 * 4 mod 64 = 60, not at frame 30's 56 */
        const unsigned char *p = cmx_frame(cam, 2);
        CHECK(p[(24 * W + 56) * 3 + 1] != 128);
        CHECK(p[(24 * W + 60) * 3 + 1] == 128);
        CHECK(p[(24 * W + 1) * 3 + 1] == 128); /* and wraps round to the left edge */
        CHECK(p[(24 * W + 2) * 3 + 1] == 255);
    }

    /* Mirror and flip, each alone and both. */
    CHECK(cmx_view(cam, 1) == 0 && cmx_view(cam, 2) == 0 && cmx_view(cam, 3) == 1);
    CHECK(cmx_set_view(cam, 1, 1) == 1);
    CHECK(cmx_view(cam, 1) == 1);
    CHECK(rgb_matches(cam, W, H, 31, 0, 1, 0));
    CHECK(cmx_set_view(cam, 2, 1) == 1);
    CHECK(rgb_matches(cam, W, H, 31, 0, 1, 1));
    CHECK(cmx_set_view(cam, 1, 0) == 1);
    CHECK(cmx_view(cam, 2) == 1);
    CHECK(rgb_matches(cam, W, H, 31, 0, 0, 1));
    CHECK(cmx_set_view(cam, 2, 0) == 1);
    CHECK(rgb_matches(cam, W, H, 31, 0, 0, 0));
    REFUSED(cmx_set_view(cam, 0, 1), 0);
    REFUSED(cmx_set_view(cam, 4, 1), 0);
    REFUSED(cmx_view(cam, 0), 0);
    REFUSED(cmx_view(cam, 4), 0);

    /* Shrink: each pixel out is the rounded mean of a block. */
    REFUSED(cmx_set_view(cam, 3, 0), 0);
    REFUSED(cmx_set_view(cam, 3, 9), 0);
    for (int s = 2; s <= 8; s += 3) { /* 2, 5, 8 */
        CHECK(cmx_set_view(cam, 3, s) == 1);
        CHECK(cmx_view(cam, 3) == s);
        CHECK(cmx_number(cam, 7) == s);
        int ow = W / s, oh = H / s, ok = 1;
        CHECK(cmx_number(cam, 1) == ow && cmx_number(cam, 2) == oh);
        CHECK(cmx_number(cam, 4) == W && cmx_number(cam, 5) == H);
        const unsigned char *p = cmx_frame(cam, 2);
        CHECK(cmx_bytes() == ow * oh * 3);
        for (int y = 0; y < oh && ok; y++)
            for (int x = 0; x < ow && ok; x++) {
                int tr = 0, tg = 0, tb = 0, r, g, b, n = s * s;
                for (int by = 0; by < s; by++)
                    for (int bx = 0; bx < s; bx++) {
                        expect_pixel(W, H, 31, x * s + bx, y * s + by, &r, &g, &b);
                        tr += r; tg += g; tb += b;
                    }
                const unsigned char *q = p + (y * ow + x) * 3;
                ok = q[0] == (tr + n / 2) / n && q[1] == (tg + n / 2) / n && q[2] == (tb + n / 2) / n;
            }
        CHECK(ok);
    }
    /* shrunk and mirrored: the mirror is of the shrunk picture */
    CHECK(cmx_set_view(cam, 3, 2) == 1 && cmx_set_view(cam, 1, 1) == 1);
    {
        const unsigned char *p = cmx_frame(cam, 2);
        CHECK(cmx_bytes() == (W / 2) * (H / 2) * 3);
        CHECK(p[0] == 0 && p[1] == 0 && p[2] == 0);                       /* the black bar is now on the left */
        CHECK(p[(W / 2 - 1) * 3] == 255 && p[(W / 2 - 1) * 3 + 2] == 255); /* and the white on the right */
    }
    CHECK(cmx_set_view(cam, 3, 1) == 1 && cmx_set_view(cam, 1, 0) == 1);
    CHECK(cmx_close(cam) == 1);

    /* A picture too small to shrink that far. */
    cam = cmx_open_sim(2, 2, 1, 0);
    CHECK(cam > 0);
    CHECK(cmx_set_view(cam, 3, 2) == 1);
    REFUSED(cmx_set_view(cam, 3, 3), 0);
    CHECK(cmx_sim_advance(cam, 1000.0) == 1);
    CHECK(cmx_grab(cam) == 1);
    (void)cmx_frame(cam, 4);
    CHECK(cmx_bytes() == 1);
    CHECK(cmx_close(cam) == 1);

    /* An odd size: nothing assumes a multiple of anything. */
    cam = cmx_open_sim(37, 23, 7, 0);
    CHECK(cam > 0);
    CHECK(cmx_sim_advance(cam, 143.0) == 1);
    CHECK(cmx_grab(cam) == 1);
    CHECK(rgb_matches(cam, 37, 23, 1, 0, 0, 0));
    CHECK(cmx_set_view(cam, 3, 3) == 1);
    CHECK(cmx_number(cam, 1) == 12 && cmx_number(cam, 2) == 7);
    (void)cmx_frame(cam, 1);
    CHECK(cmx_bytes() == 12 * 7 * 4);
    CHECK(cmx_close(cam) == 1);
    CHECK(cmx_open_count() == 0);
}

static void test_settings(void)
{
    int cam = cmx_open_sim(W, H, 30, 0);
    CHECK(cam > 0);
    CHECK(cmx_sim_advance(cam, 40.0) == 1);
    CHECK(cmx_grab(cam) == 1);

    /* brightness: -255 to 255, starts 0, no automatic */
    CHECK(cmx_setting_query(cam, 6) == 1);
    CHECK(cmx_setting_field(1) == -255);
    CHECK(cmx_setting_field(2) == 255);
    CHECK(cmx_setting_field(3) == 0);
    CHECK(cmx_setting_field(4) == -1);
    CHECK(cmx_setting_field(5) == 0); /* the maker's value */
    CHECK(cmx_setting_field(0) == 0 && cmx_setting_field(6) == 0);
    CHECK(cmx_setting_set(cam, 6, 50) == 1);
    CHECK(cmx_setting_query(cam, 6) == 1 && cmx_setting_field(3) == 50);
    /* a setting changes the NEXT frame, as on a real camera */
    CHECK(rgb_matches(cam, W, H, 1, 0, 0, 0));
    CHECK(cmx_sim_advance(cam, 34.0) == 1);
    CHECK(cmx_grab(cam) == 1);
    CHECK(rgb_matches(cam, W, H, 2, 50, 0, 0));
    CHECK(cmx_setting_set(cam, 6, -255) == 1);
    CHECK(cmx_sim_advance(cam, 34.0) == 1 && cmx_grab(cam) == 1);
    CHECK(rgb_matches(cam, W, H, 3, -255, 0, 0)); /* all black */
    REFUSED(cmx_setting_set(cam, 6, 256), 0);
    REFUSED(cmx_setting_set(cam, 6, -256), 0);
    CHECK(cmx_setting_query(cam, 6) == 1 && cmx_setting_field(3) == -255);
    REFUSED(cmx_setting_set_auto(cam, 6, 1), 0);

    /* exposure: has an automatic, on at the start; a value by hand ends it */
    CHECK(cmx_setting_query(cam, 1) == 1);
    CHECK(cmx_setting_field(1) == 1 && cmx_setting_field(2) == 10000);
    CHECK(cmx_setting_field(3) == 100 && cmx_setting_field(4) == 1 && cmx_setting_field(5) == 100);
    CHECK(cmx_setting_set(cam, 1, 500) == 1);
    CHECK(cmx_setting_query(cam, 1) == 1 && cmx_setting_field(3) == 500 && cmx_setting_field(4) == 0);
    CHECK(cmx_setting_set_auto(cam, 1, 1) == 1);
    CHECK(cmx_setting_query(cam, 1) == 1 && cmx_setting_field(4) == 1);
    CHECK(cmx_setting_set_auto(cam, 1, 0) == 1);
    CHECK(cmx_setting_query(cam, 1) == 1 && cmx_setting_field(4) == 0);
    REFUSED(cmx_setting_set(cam, 1, 0), 0);
    REFUSED(cmx_setting_set(cam, 1, 10001), 0);

    /* the settings the simulated camera lacks, and numbers that are none */
    for (int s = 2; s <= 13; s++) {
        if (s == 6) continue;
        REFUSED(cmx_setting_query(cam, s), 0);
        CHECK(cmx_setting_field(3) == 0); /* a refused question leaves no answer behind */
        REFUSED(cmx_setting_set(cam, s, 1), 0);
        REFUSED(cmx_setting_set_auto(cam, s, 1), 0);
    }
    REFUSED(cmx_setting_query(cam, 0), 0);
    REFUSED(cmx_setting_query(cam, 14), 0);
    REFUSED(cmx_setting_set(cam, 0, 1), 0);
    REFUSED(cmx_setting_set(cam, 14, 1), 0);
    REFUSED(cmx_setting_set_auto(cam, 0, 1), 0);
    REFUSED(cmx_setting_set_auto(cam, 14, 1), 0);
    CHECK(cmx_close(cam) == 1);
}

static void test_feed(void)
{
    enum { FW = 5, FH = 3 };
    unsigned char rgb[FW * FH * 3], four[FW * FH * 4];
    int cam = cmx_open_sim(FW, FH, 10, 0);
    CHECK(cam > 0);
    for (int i = 0; i < FW * FH * 3; i++) rgb[i] = (unsigned char)(i * 7 + 3); /* zeros and high bytes among them */
    rgb[4] = 0; rgb[5] = 255;

    CHECK(cmx_sim_feed(cam, rgb, FW * FH * 3, 2) == 1);
    CHECK(cmx_sim_advance(cam, 100.0) == 1 && cmx_grab(cam) == 1);
    const unsigned char *p = cmx_frame(cam, 2);
    CHECK(cmx_bytes() == FW * FH * 3);
    CHECK(memcmp(p, rgb, FW * FH * 3) == 0);

    /* fed as imageData: the first byte of each four is not a colour */
    for (int i = 0; i < FW * FH; i++) {
        four[i * 4] = 99;
        four[i * 4 + 1] = (unsigned char)(200 - i);
        four[i * 4 + 2] = (unsigned char)i;
        four[i * 4 + 3] = (unsigned char)(i * 16);
    }
    CHECK(cmx_sim_feed(cam, four, FW * FH * 4, 1) == 1);
    /* the frame held is still the old one until the camera makes another */
    CHECK(cmx_grab(cam) == 0);
    p = cmx_frame(cam, 2);
    CHECK(memcmp(p, rgb, FW * FH * 3) == 0);
    CHECK(cmx_sim_advance(cam, 100.0) == 1 && cmx_grab(cam) == 1);
    p = cmx_frame(cam, 1);
    CHECK(cmx_bytes() == FW * FH * 4);
    {
        int ok = 1;
        for (int i = 0; i < FW * FH && ok; i++)
            ok = p[i * 4] == 0 && p[i * 4 + 1] == four[i * 4 + 1] && p[i * 4 + 2] == four[i * 4 + 2] && p[i * 4 + 3] == four[i * 4 + 3];
        CHECK(ok);
    }
    /* fed as RGBA: the fourth byte is dropped */
    for (int i = 0; i < FW * FH; i++) {
        four[i * 4] = (unsigned char)(i + 1);
        four[i * 4 + 1] = (unsigned char)(i + 101);
        four[i * 4 + 2] = (unsigned char)(i + 201);
        four[i * 4 + 3] = 7;
    }
    CHECK(cmx_sim_feed(cam, four, FW * FH * 4, 3) == 1);
    CHECK(cmx_sim_advance(cam, 100.0) == 1 && cmx_grab(cam) == 1);
    p = cmx_frame(cam, 3);
    {
        int ok = 1;
        for (int i = 0; i < FW * FH && ok; i++)
            ok = p[i * 4] == i + 1 && p[i * 4 + 1] == i + 101 && p[i * 4 + 2] == i + 201 && p[i * 4 + 3] == 255;
        CHECK(ok);
    }
    /* mirrored and flipped, a fed picture turns as any other */
    CHECK(cmx_set_view(cam, 1, 1) == 1 && cmx_set_view(cam, 2, 1) == 1);
    p = cmx_frame(cam, 2);
    CHECK(p[0] == FW * FH && p[1] == FW * FH + 100 && p[2] == (unsigned char)(FW * FH + 200)); /* the last pixel first */
    CHECK(cmx_set_view(cam, 1, 0) == 1 && cmx_set_view(cam, 2, 0) == 1);

    /* refusals: a wrong length, a layout that is not a picture's, no bytes */
    REFUSED(cmx_sim_feed(cam, rgb, FW * FH * 3 - 1, 2), 0);
    REFUSED(cmx_sim_feed(cam, rgb, FW * FH * 3, 1), 0);
    REFUSED(cmx_sim_feed(cam, rgb, FW * FH, 4), 0);
    REFUSED(cmx_sim_feed(cam, rgb, FW * FH * 3, 0), 0);
    REFUSED(cmx_sim_feed(cam, NULL, FW * FH * 3, 2), 0);
    REFUSED(cmx_sim_feed(cam, rgb, -5, 2), 0);
    /* a refused feed leaves the picture fed before */
    CHECK(cmx_sim_advance(cam, 100.0) == 1 && cmx_grab(cam) == 1);
    p = cmx_frame(cam, 3);
    CHECK(p[0] == 1 && p[1] == 101);

    /* length 0: the test picture again */
    CHECK(cmx_sim_feed(cam, NULL, 0, 2) == 1);
    CHECK(cmx_sim_advance(cam, 100.0) == 1 && cmx_grab(cam) == 1);
    CHECK(rgb_matches(cam, FW, FH, 5, 0, 0, 0));
    CHECK(cmx_close(cam) == 1);
}

static void test_clock(void)
{
    int cam = cmx_open_sim(8, 8, 100, 0);
    CHECK(cam > 0);
    REFUSED(cmx_sim_advance(cam, -1.0), -1);
    REFUSED(cmx_sim_advance(cam, NAN), -1);
    REFUSED(cmx_sim_advance(cam, 1e12), -1);
    REFUSED(cmx_sim_advance(0, 10.0), -1);
    CHECK(cmx_sim_advance(cam, 0.0) == 0);
    /* small steps add up exactly: 100 steps of 2.5 ms are 25 frames */
    {
        int made = 0;
        for (int i = 0; i < 100; i++) made += cmx_sim_advance(cam, 2.5);
        CHECK(made == 25);
    }
    CHECK(cmx_frame_count(cam, 2) == 25.0);
    /* a day at 100 a second */
    CHECK(cmx_sim_advance(cam, 86400000.0) == 8640000);
    CHECK(cmx_frame_count(cam, 2) == 8640025.0);
    CHECK(cmx_grab(cam) == 1);
    CHECK(rgb_matches(cam, 8, 8, 8640025L, 0, 0, 0));
    CHECK(cmx_close(cam) == 1);

    /* A live one follows the real clock, and its clock cannot be moved. */
    cam = cmx_open_sim(16, 16, 50, 1);
    CHECK(cam > 0);
    REFUSED(cmx_sim_advance(cam, 10.0), -1);
    sleep_ms(150);
    CHECK(cmx_has_frame(cam) == 1);
    CHECK(cmx_grab(cam) == 1);
    {
        double delivered = cmx_frame_count(cam, 2);
        CHECK(delivered >= 2.0 && delivered < 500.0);
        (void)cmx_frame(cam, 2);
        CHECK(cmx_bytes() == 16 * 16 * 3);
    }
    CHECK(cmx_close(cam) == 1);
}

static void test_handles(void)
{
    int cam = cmx_open_sim(8, 8, 10, 0);
    CHECK(cam > 0);
    CHECK(cmx_sim_advance(cam, 100.0) == 1 && cmx_grab(cam) == 1);
    CHECK(cmx_close(cam) == 1);

    /* Everything on a closed handle is a harmless no. */
    CHECK(cmx_is_valid(cam) == 0);
    CHECK(cmx_is_sim(cam) == 0);
    CHECK(cmx_close(cam) == 0);
    REFUSED(cmx_number(cam, 1), 0);
    REFUSED(cmx_has_frame(cam), 0);
    REFUSED(cmx_grab(cam), 0);
    REFUSED(cmx_frame_count(cam, 1) != 0.0, 0);
    (void)cmx_frame(cam, 2);
    CHECK(cmx_bytes() == 0);
    REFUSED(cmx_set_view(cam, 1, 1), 0);
    REFUSED(cmx_view(cam, 1), 0);
    REFUSED(cmx_setting_query(cam, 6), 0);
    REFUSED(cmx_setting_set(cam, 6, 1), 0);
    REFUSED(cmx_setting_set_auto(cam, 1, 1), 0);
    REFUSED(cmx_sim_advance(cam, 1.0), -1);
    REFUSED(cmx_sim_feed(cam, (const unsigned char *)"abc", 3, 2), 0);
    {
        static const int never[] = {0, -1, 1, 17, 32, 33, 0x7fffffff, -0x7fffffff - 1};
        for (size_t i = 0; i < sizeof never / sizeof never[0]; i++) {
            CHECK(cmx_is_valid(never[i]) == 0);
            CHECK(cmx_close(never[i]) == 0);
            CHECK(cmx_grab(never[i]) == 0);
        }
    }

    /* The slot's next camera does not answer to the old number. */
    int again = cmx_open_sim(8, 8, 10, 0);
    CHECK(again > 0 && again != cam);
    CHECK(cmx_is_valid(cam) == 0 && cmx_is_valid(again) == 1);

    /* Sixteen at once, and the seventeenth refused. */
    int held[16];
    held[0] = again;
    for (int i = 1; i < 16; i++) {
        held[i] = cmx_open_sim(4 + i, 4, 10, 0);
        CHECK(held[i] > 0);
    }
    CHECK(cmx_open_count() == 16);
    REFUSED(cmx_open_sim(4, 4, 10, 0), 0);
    for (int i = 0; i < 16; i++) CHECK(cmx_number(held[i], 4) == (i == 0 ? 8 : 4 + i));
    CHECK(cmx_close(held[5]) == 1);
    CHECK(cmx_open_count() == 15);
    held[5] = cmx_open_sim(99, 4, 10, 0);
    CHECK(held[5] > 0 && cmx_number(held[5], 4) == 99);
    CHECK(cmx_close_all() == 16);
    CHECK(cmx_open_count() == 0);
    for (int i = 0; i < 16; i++) CHECK(cmx_is_valid(held[i]) == 0);
    CHECK(cmx_close_all() == 0);
}

/* Every real camera of this machine. */
static void test_real_cameras(void)
{
    const char *require = getenv("CAMXT_TEST_REQUIRE_CAMERA");
    int required = require != NULL && require[0] == '1';
    int n = cmx_refresh();
    CHECK(n >= 0);
    printf("NOTE cameras on this machine: %d\n", n);
    if (n == 0) {
        if (required) CHECK(!"CAMXT_TEST_REQUIRE_CAMERA=1 and this machine has no camera");
        else printf("NOTE no camera here: the real-camera section did not run\n");
        return;
    }
    for (int d = 1; d <= n; d++) {
        char name[256];
        snprintf(name, sizeof name, "%s", cmx_device_name(d));
        CHECK(strlen(name) > 0);
        CHECK(strlen(cmx_device_id(d)) > 0);
        int formats = cmx_format_count(d);
        printf("NOTE camera %d: %s, %d format(s)\n", d, name, formats);
        for (int f = 1; f <= formats && f <= 5; f++) {
            int w = cmx_format_number(d, f, 1), h = cmx_format_number(d, f, 2), fps = cmx_format_number(d, f, 3);
            char code[8];
            snprintf(code, sizeof code, "%s", cmx_format_code(d, f));
            CHECK(w > 0 && h > 0);
            int usable = cmx_format_number(d, f, 4);
            CHECK(strlen(code) == 4);
            CHECK(usable == 0 || usable == 1);
            printf("NOTE   format %d: %d x %d at %d, %s%s\n", f, w, h, fps, code, usable ? "" : " (cannot be shown)");
            if (!usable) REFUSED(cmx_open(d, f), 0);
        }
        REFUSED(cmx_format_number(d, formats + 1, 1), 0);
        REFUSED(cmx_open(d, formats + 1), 0);
    }

    /* The first camera with a format, opened near 640 by 480. */
    int device = 0, format = 0;
    for (int d = 1; d <= n && !device; d++)
        if (cmx_format_find(d, 640, 480, 0) > 0) device = d;
    if (!device) {
        if (required) CHECK(!"no camera offers a format that can be shown");
        return;
    }
    format = cmx_format_find(device, 640, 480, 0);
    CHECK(format >= 1 && format <= cmx_format_count(device));
    CHECK(cmx_format_number(device, format, 4) == 1);
    int w = cmx_format_number(device, format, 1), h = cmx_format_number(device, format, 2);
    int cam = cmx_open(device, format);
    if (cam == 0) {
        printf("NOTE camera %d would not open: %s\n", device, cmx_last_error());
        if (required) CHECK(!"the camera would not open");
        return;
    }
    CHECK(cmx_is_valid(cam) == 1 && cmx_is_sim(cam) == 0);
    CHECK(cmx_number(cam, 1) == w && cmx_number(cam, 2) == h && cmx_number(cam, 6) == device);
    REFUSED(cmx_refresh(), -1); /* looking again would close it */
    REFUSED(cmx_sim_advance(cam, 10.0), -1);
    REFUSED(cmx_sim_feed(cam, (const unsigned char *)"abc", 3, 2), 0);

    int got = 0;
    for (int waited = 0; waited < 10000 && !got; waited += 20) {
        got = cmx_grab(cam);
        if (!got) sleep_ms(20);
    }
    if (!got) {
        printf("NOTE camera %d opened at %d x %d and gave no frame in ten seconds\n", device, w, h);
        if (required) CHECK(!"the camera gave no frame");
    } else {
        const unsigned char *p = cmx_frame(cam, 2);
        CHECK(cmx_bytes() == w * h * 3);
        double sum = 0;
        int low = 255, high = 0;
        for (int i = 0; i < w * h * 3; i++) {
            sum += p[i];
            if (p[i] < low) low = p[i];
            if (p[i] > high) high = p[i];
        }
        printf("NOTE camera %d: a %d x %d frame, mean %.1f, from %d to %d\n", device, w, h, sum / (w * h * 3.0), low, high);
        if (required) CHECK(high > low); /* a picture, not one flat colour */
        /* a few more: frames keep coming */
        int more = 0;
        for (int waited = 0; waited < 5000 && more < 3; waited += 20) {
            if (cmx_grab(cam)) more++;
            else sleep_ms(20);
        }
        if (required) CHECK(more == 3);
        CHECK(cmx_frame_count(cam, 1) == 1.0 + more);
        CHECK(cmx_frame_count(cam, 2) >= cmx_frame_count(cam, 1));
        (void)cmx_frame(cam, 1);
        CHECK(cmx_bytes() == w * h * 4);
        CHECK(cmx_set_view(cam, 3, 2) == 1);
        (void)cmx_frame(cam, 4);
        CHECK(cmx_bytes() == (w / 2) * (h / 2));
    }
    for (int s = 1; s <= 13; s++) {
        static const char *names[] = {"", "exposure", "focus", "zoom", "whitebalance", "gain",
                                      "brightness", "contrast", "saturation", "gamma", "hue",
                                      "sharpness", "backlight", "powerline"};
        if (cmx_setting_query(cam, s)) {
            int lo = cmx_setting_field(1), hi = cmx_setting_field(2), value = cmx_setting_field(3);
            printf("NOTE   %s: %d to %d, now %d, automatic %d, maker's %d\n", names[s], lo, hi, value, cmx_setting_field(4), cmx_setting_field(5));
            CHECK(lo <= hi);
            REFUSED(cmx_setting_set(cam, s, hi < 0x7fffffff ? hi + 1 : lo - 1), 0);
        } else {
            CHECK(strlen(cmx_last_error()) > 0);
        }
    }
    CHECK(cmx_close(cam) == 1);
    CHECK(cmx_is_valid(cam) == 0);
    CHECK(cmx_refresh() >= 0);
    CHECK(cmx_close_all() == 0);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    test_library();
    test_no_such_camera();
    test_frames();
    test_settings();
    test_feed();
    test_clock();
    test_handles();
    test_real_cameras();
    if (g_failures) {
        printf("camxt smoke test: %d of %d checks FAILED\n", g_failures, g_checks);
        return 1;
    }
    printf("camxt smoke test: OK - %d checks\n", g_checks);
    return 0;
}
