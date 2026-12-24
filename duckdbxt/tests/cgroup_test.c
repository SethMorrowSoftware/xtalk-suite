/*
 * cgroup_test.c - a database opens where the system refuses to say what
 * memory limit the process has. Linux and Android only (CMakeLists.txt).
 *
 * An Android app may see its cgroup's memory.max but neither stat() nor
 * open() it, and DuckDB 1.5.6 as released could end the process over that
 * (src/duckdb_edits.cmake has the story). No test machine refuses those
 * files on request, so this program does: it defines access, stat and open
 * itself, and the library, which imports them, gets these. Only the cgroup
 * files are touched; every other call goes on to the C library.
 *
 * A refused stat() leaves its struct unspecified. Here it is filled in as a
 * regular file, the leftover that made the crash, so an answer read from it
 * fails every time instead of now and then.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
/* The fortified headers (the NDK's Release build asks for them) wrap open()
 * and stat() in functions of their own, which would clash with these. */
#undef _FORTIFY_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int ddx_open(const char *path, const char *options);
void ddx_close(int db);
const char *ddx_last_error(void);
const char *ddx_query_text(int db, const char *sql, int flags);

#define FAKE_GROUP "/ddx-cgroup-test"
#define FAKE_FILE  "cgroup-test.txt"

enum { PASS_ON, STAT_REFUSED, READ_REFUSED };
static int g_mode = PASS_ON;
static int g_stats = 0, g_opens = 0;

static int limit_file(const char *path)
{
    return g_mode != PASS_ON && path && strncmp(path, "/sys/fs/cgroup", 14) == 0 &&
           (strstr(path, "/memory.max") || strstr(path, "/cpu.max"));
}

static void *next(const char *name)
{
    void *f = dlsym(RTLD_NEXT, name);
    if (!f) {
        printf("no %s to pass on to\n", name);
        exit(98);
    }
    return f;
}

int access(const char *path, int mode)
{
    int (*real)(const char *, int);
    if (limit_file(path)) return 0;
    *(void **)&real = next("access");
    return real(path, mode);
}

/* The answer to a stat of a limit file, whichever name asked. */
#define STAT_LIMIT(st)                       \
    do {                                     \
        g_stats++;                           \
        memset((st), 0, sizeof *(st));       \
        (st)->st_mode = S_IFREG | 0444;      \
        if (g_mode == READ_REFUSED) return 0; \
        errno = EACCES;                      \
        return -1;                           \
    } while (0)

int stat(const char *path, struct stat *st)
{
    int (*real)(const char *, struct stat *);
    if (limit_file(path)) STAT_LIMIT(st);
    *(void **)&real = next("stat");
    return real(path, st);
}

int stat64(const char *path, struct stat64 *st)
{
    int (*real)(const char *, struct stat64 *);
    if (limit_file(path)) STAT_LIMIT(st);
    *(void **)&real = next("stat64");
    return real(path, st);
}

#ifdef __GLIBC__
/* What stat() is called before glibc 2.33, the release builds' glibc. */
int __xstat(int version, const char *path, struct stat *st)
{
    int (*real)(int, const char *, struct stat *);
    if (limit_file(path)) STAT_LIMIT(st);
    *(void **)&real = next("__xstat");
    return real(version, path, st);
}

int __xstat64(int version, const char *path, struct stat64 *st)
{
    int (*real)(int, const char *, struct stat64 *);
    if (limit_file(path)) STAT_LIMIT(st);
    *(void **)&real = next("__xstat64");
    return real(version, path, st);
}
#endif

/* Refuses a limit file; hands /proc/self/cgroup's reader the fake group. */
static int open_as(const char *name, const char *path, int flags, int mode)
{
    int (*real)(const char *, int, ...);
    if (limit_file(path)) {
        g_opens++;
        errno = EACCES;
        return -1;
    }
    if (g_mode != PASS_ON && path && strcmp(path, "/proc/self/cgroup") == 0)
        path = FAKE_FILE;
    *(void **)&real = next(name);
    return real(path, flags, mode);
}

int open(const char *path, int flags, ...)
{
    int mode = 0;
    if (flags & O_CREAT) {
        va_list a;
        va_start(a, flags);
        mode = va_arg(a, int);
        va_end(a);
    }
    return open_as("open", path, flags, mode);
}

int open64(const char *path, int flags, ...)
{
    int mode = 0;
    if (flags & O_CREAT) {
        va_list a;
        va_start(a, flags);
        mode = va_arg(a, int);
        va_end(a);
    }
    return open_as("open64", path, flags, mode);
}

/* The fortified open(): Android's NDK and some distributions call it. */
int __open_2(const char *path, int flags)
{
    return open_as("open", path, flags, 0);
}

static int g_failed = 0;

static void check(const char *what, int ok)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) {
        printf("     %s\n", ddx_last_error());
        g_failed++;
    }
}

static void opens_and_answers(const char *what, int mode)
{
    int db;
    g_mode = mode;
    g_stats = g_opens = 0;
    db = ddx_open("", "");
    g_mode = PASS_ON;
    check(what, db > 0);
    check("and answers", strcmp(ddx_query_text(db, "SELECT 6 * 7", 0), "42") == 0);
    ddx_close(db);
}

int main(void)
{
    FILE *f;
    setvbuf(stdout, NULL, _IONBF, 0); /* an abort must not lose the lines before it */
    f = fopen(FAKE_FILE, "wb");
    if (!f) {
        printf("cannot write %s\n", FAKE_FILE);
        return 98;
    }
    fputs("0::" FAKE_GROUP "\n", f);
    fclose(f);

    opens_and_answers("a database opens where its limits' stat() is refused", STAT_REFUSED);
    check("the library asked this program about them", g_stats > 0);
    check("and did not take a refused stat() for a file", g_opens == 0);
    opens_and_answers("a database opens where its limits can be seen and not read", READ_REFUSED);
    check("the library tried to read them here", g_opens > 0);

    remove(FAKE_FILE);
    printf("cgroup test: %s\n", g_failed ? "FAILED" : "passed");
    return g_failed ? 1 : 0;
}
