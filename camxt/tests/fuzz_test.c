/*
 * fuzz_test.c - random calls with random arguments, on simulated cameras.
 *
 * The smoke test proves the answers; this one proves there is no sequence
 * of calls, with whatever numbers, that crashes the library, reads outside
 * a buffer or leaks (it is built and run under ASan and UBSan). A stack is
 * script: it WILL ask for layout 4000, shrink a picture by -3 and grab from
 * a camera closed long ago.
 *
 * Real cameras are left alone: no device is opened, so the test is the
 * same on every machine. The calls that only ask about real cameras
 * (names, formats) are made, with every kind of number.
 *
 * Deterministic: a fixed list of seeds (or the ones named on the command
 * line), so a failure is a seed that can be run again.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmx_exports.h"

static uint64_t g_state;

static uint32_t rnd(void)
{
    g_state ^= g_state << 13;
    g_state ^= g_state >> 7;
    g_state ^= g_state << 17;
    return (uint32_t)(g_state >> 16);
}

/* Mostly sensible numbers, sometimes absurd ones. */
static int num(int sensible)
{
    switch (rnd() % 12) {
    case 0: return -1;
    case 1: return 0;
    case 2: return (int)rnd();
    case 3: return -(int)(rnd() & 0xffff);
    case 4: return sensible + 1;
    case 5: return 0x7fffffff;
    default: return sensible > 0 ? 1 + (int)(rnd() % (uint32_t)sensible) : 0;
    }
}

static double real(double top)
{
    switch (rnd() % 10) {
    case 0: return -1.0;
    case 1: return 0.0;
    case 2: return 1e300;
    case 3: return top * 2.0;
    default: return top * (double)(rnd() % 10001) / 10000.0;
    }
}

#define POOL 20
#define FEED_MAX (96 * 96 * 4)

static void run(uint64_t seed, int steps)
{
    static unsigned char pixels[FEED_MAX];
    int handles[POOL];
    volatile unsigned long sink = 0;
    g_state = seed * 0x9E3779B97F4A7C15ull + 1;
    memset(handles, 0, sizeof handles);
    for (size_t i = 0; i < sizeof pixels; i++) pixels[i] = (unsigned char)rnd();
    for (int step = 0; step < steps; step++) {
        int slot = (int)(rnd() % POOL);
        /* now and then a handle that was never one */
        int h = (rnd() % 16 == 0) ? num(600) : handles[slot];
        switch (rnd() % 26) {
        case 0:
        case 1: {
            /* mostly small pictures: the test is about the calls */
            int w = (rnd() % 8 == 0) ? num(9000) : 2 + (int)(rnd() % 95);
            int hh = (rnd() % 8 == 0) ? num(9000) : 2 + (int)(rnd() % 95);
            int made = cmx_open_sim(w, hh, num(240), 0);
            if (made) {
                if (handles[slot]) cmx_close(handles[slot]);
                handles[slot] = made;
            }
            break;
        }
        case 2:
            cmx_close(h);
            if (h == handles[slot]) handles[slot] = 0;
            break;
        case 3: sink += (unsigned long)cmx_sim_advance(h, real(2000.0)); break;
        case 4:
        case 5: sink += (unsigned long)cmx_grab(h); break;
        case 6:
        case 7:
        case 8: {
            const unsigned char *p = cmx_frame(h, num(4));
            int n = cmx_bytes();
            /* read every byte handed out: ASan sees a short buffer */
            for (int i = 0; i < n; i++) sink += p[i];
            break;
        }
        case 9: sink += (unsigned long)cmx_set_view(h, num(3), num(8)); break;
        case 10: sink += (unsigned long)cmx_view(h, num(3)); break;
        case 11: sink += (unsigned long)cmx_number(h, num(7)); break;
        case 12: sink += (unsigned long)cmx_has_frame(h); break;
        case 13: sink += (unsigned long)cmx_frame_count(h, num(2)); break;
        case 14: sink += (unsigned long)cmx_setting_query(h, num(13)); break;
        case 15: sink += (unsigned long)cmx_setting_field(num(5)); break;
        case 16: sink += (unsigned long)cmx_setting_set(h, num(13), num(300) - 150); break;
        case 17: sink += (unsigned long)cmx_setting_set_auto(h, num(13), num(1)); break;
        case 18: {
            /* a right-sized picture half the time, any length otherwise */
            int layout = num(3);
            int w = cmx_number(h, 4), hh = cmx_number(h, 5);
            int per = layout == 2 ? 3 : 4;
            int length = (rnd() % 2) ? w * hh * per : (int)(rnd() % FEED_MAX);
            if (length < 0 || length > FEED_MAX) length = FEED_MAX;
            sink += (unsigned long)cmx_sim_feed(h, pixels, length, layout);
            break;
        }
        case 19: sink += (unsigned long)cmx_sim_feed(h, NULL, num(10), num(3)); break;
        case 20: sink += strlen(cmx_device_name(num(3))) + strlen(cmx_device_id(num(3))); break;
        case 21: sink += (unsigned long)cmx_format_count(num(3)) + (unsigned long)cmx_format_number(num(3), num(5), num(3)); break;
        case 22: sink += strlen(cmx_format_code(num(3), num(5))) + (unsigned long)cmx_format_find(num(3), num(2000), num(2000), num(60)); break;
        case 23: sink += (unsigned long)cmx_is_valid(h) + (unsigned long)cmx_is_sim(h) + (unsigned long)cmx_open_count(); break;
        case 24: sink += strlen(cmx_last_error()) + strlen(cmx_version()) + (unsigned long)cmx_set_log_level(num(8)); break;
        default:
            if (rnd() % 40 == 0) {
                cmx_close_all();
                memset(handles, 0, sizeof handles);
            }
            break;
        }
    }
    cmx_close_all();
    if (cmx_open_count() != 0) {
        printf("FAIL seed %llu: %d cameras still open after close_all\n", (unsigned long long)seed, cmx_open_count());
        exit(1);
    }
    (void)sink;
}

int main(int argc, char **argv)
{
    int steps = 4000, seeds = 0;
    if (cmx_abi_version() != 1) {
        printf("FAIL: ABI %d\n", cmx_abi_version());
        return 1;
    }
    cmx_set_log_level(0);
    (void)cmx_has_cameras();
    (void)cmx_permission();
    (void)cmx_device_count();
    if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            run((uint64_t)strtoull(argv[i], NULL, 10), steps);
            seeds++;
        }
    } else {
        for (uint64_t seed = 1; seed <= 60; seed++) {
            run(seed, steps);
            seeds++;
        }
    }
    (void)cmx_refresh();
    cmx_close_all();
    printf("camxt fuzz test: OK - %d seed(s) of %d calls\n", seeds, steps);
    return 0;
}
