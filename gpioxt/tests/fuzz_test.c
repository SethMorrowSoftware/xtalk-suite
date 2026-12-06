/*
 * fuzz_test.c - random calls with random arguments, on the simulator.
 *
 * The smoke test proves the answers; this one proves there is no sequence
 * of calls, with whatever numbers, that crashes the library, reads outside
 * a buffer or leaks (it is built and run under ASan and UBSan). A stack is
 * script: it WILL pass a line number of 4000, a negative count and a handle
 * closed long ago.
 *
 * Deterministic: a fixed list of seeds (or the ones named on the command
 * line), so a failure is a seed that can be run again.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gpx_exports.h"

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
    default: return sensible > 0 ? (int)(rnd() % (uint32_t)sensible) : 0;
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

#define POOL 12

static void run(uint64_t seed, int steps)
{
    int handles[POOL];
    unsigned char bytes[512];
    int i, step;
    g_state = seed * 0x9E3779B97F4A7C15ull + 1;
    memset(handles, 0, sizeof handles);
    for (i = 0; i < (int)sizeof bytes; i++) bytes[i] = (unsigned char)rnd();
    for (step = 0; step < steps; step++) {
        int slot = (int)(rnd() % POOL);
        /* sometimes a made-up handle, usually one from the pool (live or stale) */
        int h = (rnd() % 20 == 0) ? num(100000) : handles[slot];
        int gpio = num(40);
        switch (rnd() % 40) {
        case 0: gpx_close(handles[slot]); handles[slot] = gpx_chip_open_sim(num(64)); break;
        case 1: gpx_close(handles[slot]); handles[slot] = gpx_i2c_open_sim(num(127)); break;
        case 2: gpx_close(handles[slot]); handles[slot] = gpx_spi_open_sim(); break;
        case 3: gpx_close(h); break;
        case 4: gpx_claim_input(h, gpio, num(3)); break;
        case 5: gpx_claim_output(h, gpio, num(2)); break;
        case 6: gpx_claim_alert(h, gpio, num(4), num(3)); break;
        case 7: gpx_release(h, gpio); break;
        case 8: gpx_read(h, gpio); break;
        case 9: gpx_write(h, gpio, num(2)); break;
        case 10: gpx_set_debounce(h, gpio, num(20000)); break;
        case 11: gpx_set_watchdog(h, gpio, num(200000)); break;
        case 12: gpx_pwm(h, gpio, real(10000.0), real(100.0)); break;
        case 13: gpx_servo(h, gpio, num(2500)); break;
        case 14: gpx_pulse(h, gpio, num(5000), num(5000), num(50)); break;
        case 15: gpx_tx_stop(h, gpio); break;
        case 16: gpx_tx_busy(h, gpio); break;
        case 17: gpx_sim_drive(h, gpio, num(2)); break;
        case 18: gpx_sim_advance(h, real(500000.0)); break;
        case 19: gpx_sim_value(h, gpio, num(9)); break;
        case 20: gpx_event_count(h); gpx_events_dropped(h); break;
        case 21:
            if (gpx_event_next(h)) {
                gpx_event_gpio(h);
                gpx_event_level(h);
                gpx_event_time(h);
            }
            break;
        case 22: gpx_text_length(gpx_chip_text(h, num(2))); gpx_chip_lines(h); break;
        case 23: gpx_text_length(gpx_line_text(h, gpio, num(2))); gpx_line_mode(h, gpio); break;
        case 24: gpx_i2c_read_byte(h, num(256)); break;
        case 25: gpx_i2c_write_byte(h, num(256), num(256)); break;
        case 26: gpx_i2c_read_word(h, num(256)); break;
        case 27: gpx_i2c_write_word(h, num(256), num(65536)); break;
        case 28: {
            int n = gpx_i2c_read(h, (rnd() & 1) ? -1 : num(256), num(700));
            if (n > 0) {
                const unsigned char *in = gpx_bytes();
                volatile unsigned char sum = 0;
                for (i = 0; i < n; i++) sum = (unsigned char)(sum + in[i]); /* every byte is readable */
                if (gpx_bytes_length() != n) abort();
            }
            break;
        }
        case 29: {
            /* a count the buffer really holds: the caller owns that promise */
            int n = (int)(rnd() % (sizeof bytes + 1));
            int count = (rnd() % 8 == 0) ? -(int)(rnd() % 50) : n;
            gpx_i2c_write(h, (rnd() & 1) ? -1 : num(256), bytes, count);
            break;
        }
        case 30: {
            int n = (int)(rnd() % (sizeof bytes + 1));
            int got = gpx_spi_transfer(h, bytes, (rnd() % 8 == 0) ? -3 : n);
            if (got > 0 && memcmp(gpx_bytes(), bytes, (size_t)got) != 0) abort();
            break;
        }
        case 31: gpx_spi_transfer(h, gpx_bytes(), gpx_bytes_length()); break;
        case 32: gpx_is_valid(h); gpx_kind(h); gpx_is_sim(h); break;
        case 33: gpx_text_length(gpx_last_error()); gpx_text_length(gpx_library_version()); break;
        case 34: gpx_i2c_write(h, num(256), NULL, num(8)); gpx_spi_transfer(h, NULL, num(8)); break;
        case 35:
            /* the hardware opens, with numbers that name nothing real */
            gpx_close(gpx_chip_open(200 + (int)(rnd() % 56)));
            gpx_close(gpx_i2c_open(200 + (int)(rnd() % 56), num(127)));
            gpx_close(gpx_spi_open(200 + (int)(rnd() % 56), num(4), num(1000000), num(4)));
            break;
        case 36: {
            /* a burst of changes on one pin: the queue's wrap */
            int n = (int)(rnd() % 3000);
            for (i = 0; i < n; i++) gpx_sim_drive(h, gpio, i & 1);
            break;
        }
        default:
            if (gpx_open_count() < 0 || gpx_open_count() > 64) abort();
            if (gpx_abi_version() != 1 || gpx_has_hardware() < 0) abort();
            break;
        }
    }
    for (i = 0; i < POOL; i++) gpx_close(handles[i]);
    if (gpx_open_count() != 0) {
        printf("FAIL seed %llu: %d handles left open\n", (unsigned long long)seed, gpx_open_count());
        exit(1);
    }
}

int main(int argc, char **argv)
{
    int i, seeds = 0;
    if (argc > 1) {
        for (i = 1; i < argc; i++) {
            run(strtoull(argv[i], NULL, 10), 20000);
            seeds++;
        }
    } else {
        for (i = 1; i <= 60; i++) {
            run((uint64_t)i, 20000);
            seeds++;
        }
    }
    printf("gpioxt fuzz test: OK - %d seeds\n", seeds);
    return 0;
}
