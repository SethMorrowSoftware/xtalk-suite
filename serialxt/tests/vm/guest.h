/*
 * guest.h - what the tests that run inside the virtual machine share: the
 * numbers the binding passes, a check, and waiting for something to happen.
 */
#ifndef GUEST_H
#define GUEST_H

#if !defined(_GNU_SOURCE)
    #define _GNU_SOURCE
#endif
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "srx_exports.h"

/* src/serialxt.lcb names the same ones */
#define PARITY_NONE 0
#define PARITY_ODD 1
#define PARITY_EVEN 2
#define PARITY_MARK 3
#define PARITY_SPACE 4
#define LINE_CTS 1
#define LINE_DSR 2
#define LINE_DCD 4
#define LINE_RING 8
#define LINE_BREAK 64
#define EVT_CTS 1
#define EVT_DSR 2
#define EVT_DCD 3
#define EVT_RING 4
#define EVT_BREAK 5
#define EVT_FRAMING 6
#define EVT_PARITY 7
#define EVT_OVERRUN 8
#define EVT_SENT 10
#define EVT_LOST 11

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(condition) \
    do { \
        g_checks++; \
        if (!(condition)) { \
            g_failures++; \
            printf("FAIL line %d: %s   (last error: %s)\n", __LINE__, #condition, srx_last_error()); \
        } \
    } while (0)

static inline void sleep_ms(int ms)
{
    struct timespec t;
    t.tv_sec = ms / 1000;
    t.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&t, NULL);
}

static inline double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}

/* Waits until `condition` holds, at most `ms`, and checks that it does. */
#define SOON(condition, ms) \
    do { \
        double until_ = now_ms() + (ms); \
        while (!(condition) && now_ms() < until_) sleep_ms(2); \
        CHECK(condition); \
    } while (0)

static inline int text_is(const char *text, const char *want)
{
    if (strcmp(text, want) == 0) return 1;
    printf("     got [%s], wanted [%s]\n", text, want);
    return 0;
}

/* The next event of a kind, within `ms`; its value, or -1. Others go by. */
static inline int event_of(int port, int kind, int ms)
{
    double until = now_ms() + ms;
    do {
        while (srx_event_next(port)) {
            if (srx_event_kind(port) == kind) return srx_event_value(port);
        }
        sleep_ms(2);
    } while (now_ms() < until);
    return -1;
}

static inline void drop_events(int port)
{
    while (srx_event_next(port)) {
    }
}

static inline int write_text(int port, const char *text)
{
    return srx_write(port, (const unsigned char *)text, (int)strlen(text));
}

/* The last line, and what the program ends with. */
static inline int verdict(const char *name)
{
    if (g_failures) printf("serialxt %s test: %d of %d checks FAILED\n", name, g_failures, g_checks);
    else printf("serialxt %s test: OK - %d checks\n", name, g_checks);
    return g_failures ? 1 : 0;
}

#endif
