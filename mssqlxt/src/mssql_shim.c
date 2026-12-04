/*
 * mssql_shim.c
 * ----------------------------------------------------------------------------
 * The C shim of mssqlxt: Microsoft SQL Server (and Azure SQL) over FreeTDS's
 * DB-Library, behind a flat C ABI that the xTalk Builder (LCB) foreign
 * function interface can call. pdfxt/src/pdfium_shim.c is this file's
 * ancestor for the loading half, and duckdbxt's shim for the SQL half; the
 * conventions of both are kept:
 *
 *   - A connection, a result and a running query are positive 32-bit int
 *     handles (0 = invalid), each of its own KIND, generation tagged: a
 *     closed handle stays dead after its slot is reused, and a result handed
 *     where a connection is expected is refused.
 *   - Rows, columns and parameters are numbered from 1, as script counts.
 *   - A text result is a pointer to a buffer this file owns (UTF-8),
 *     measured by msx_text_length. The binding copies at once and script is
 *     single-threaded. NEVER a string the engine would free.
 *   - A count that can pass 2^31 crosses as a double.
 *
 * FREETDS IS NOT LINKED. IT IS LOADED. FreeTDS is LGPL; this shim is MIT.
 * FreeTDS's DB-Library is built by this member's CMake as a SEPARATE shared
 * library, freetds.dll / freetds.so / freetds.dylib, shipped beside this one,
 * and this file loads it at run time from its own folder, by full path, and
 * resolves each function by name. So a user can replace that one file with
 * their own build of FreeTDS (the LGPL's condition), and nothing of FreeTDS is
 * inside this library. If the file is missing, nothing crashes: every call
 * returns 0 or empty and msx_last_error says where it looked. Each pointer is
 * declared with typeof the pinned header's own declaration, so a changed
 * signature in a new pin is a compile error here.
 *
 * NO CALLBACK REACHES SCRIPT (suite rule 1). DB-Library reports errors and
 * server messages through two handlers; they run INSIDE the DB-Library call
 * that caused them, on the caller's thread, and only copy text into this
 * file's buffers. The error handler always answers INT_CANCEL: INT_EXIT would
 * make DB-Library call exit() and take the engine down with it.
 *
 * A long query does not have to freeze the stack: msx_query_start sends it
 * and returns; msx_query_step waits on the connection's socket for at most
 * the time given; msx_query_finish reads the answer. DB-Library's own dbpoll
 * is not implemented in FreeTDS, so the wait is a select() on the socket
 * dbiordesc names.
 *
 * Parameters. A prepared statement here is a statement and its values, kept
 * on this side: it is sent as sp_executesql with a declaration of each
 * parameter's type and the values as literals this file writes (text as
 * N'...' with every quote doubled, numbers with a '.', binary as 0x...). The
 * server binds them as parameters, so a value is never parsed as SQL.
 *
 * DB-Library is not thread-safe and neither is this file: one thread, the
 * script's.
 * ----------------------------------------------------------------------------
 */

#if !defined(_WIN32)
    #define _GNU_SOURCE 1          /* dladdr */
#endif

#include "sybfront.h"
#include "sybdb.h"

#include <errno.h>
#include <locale.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <windows.h>
    #define LC_API __declspec(dllexport)
#else
    #include <dlfcn.h>
    #if defined(__APPLE__)
        #include <xlocale.h>   /* newlocale / uselocale / LC_NUMERIC_MASK */
    #endif
    #include <sys/select.h>
    #include <sys/time.h>
    #define LC_API __attribute__((visibility("default")))
#endif

/* The TDS 7 wire types sybdb.h leaves out. dbcoltype() hands some of them
 * through unmapped (nvarchar, uniqueidentifier, xml), so the readers name
 * them by their protocol numbers, which are fixed by MS-TDS 2.2.5.4. */
#define MSX_SYBUNIQUE 36
#define MSX_XSYBVARBINARY 165
#define MSX_XSYBVARCHAR 167
#define MSX_XSYBBINARY 173
#define MSX_XSYBCHAR 175
#define MSX_XSYBNVARCHAR 231
#define MSX_XSYBNCHAR 239
#define MSX_SYBMSXML 241

/* Bump when the exported ABI changes; src/mssqlxt.lcb's checkABI() names the
 * same number and refuses a library that answers another. */
#define MSX_ABI_VERSION 1

/* The FreeTDS this was compiled against. CMakeLists.txt passes the pin. */
#ifndef MSX_FREETDS_PIN
    #define MSX_FREETDS_PIN "unknown"
#endif

/* THE LIMITS, each named in the API page.
 *
 *   one text result                 256 MB (page a result with msx_result_text)
 *   one value kept in a result      64 MB (DB-Library's TEXTSIZE is set to it)
 *   rows kept in one result         all of them, in memory, until it is freed
 *   result sets kept in one result  1000
 *   parameters of one statement     2000 (the server's limit is 2100)
 *   open handles of all kinds       4095
 *   a login string (server, user)   DB-Library's own: 512 bytes
 */
#define MSX_MAX_TEXT     (256u * 1024u * 1024u)
#define MSX_MAX_VALUE    (64 * 1024 * 1024)
#define MSX_MAX_SETS     1000
#define MSX_MAX_PARAMS   2000
#define MSX_MAX_SLOTS    4095
#define MSX_MAX_OPTIONS  64

/* ------------------------------------------------------------------ */
/* Text out, and the last refusal.                                     */
/* ------------------------------------------------------------------ */
typedef struct buf { char *p; size_t n, cap; int oom; } buf;

static void buf_reset(buf *b) { b->n = 0; b->oom = 0; if (b->p) b->p[0] = 0; }
static int buf_add(buf *b, const char *s, size_t n)
{
    if (b->oom) return 0;
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 256;
        while (cap < b->n + n + 1) {
            if (cap > ((size_t)-1) / 2) { b->oom = 1; return 0; }
            cap *= 2;
        }
        char *p = (char *)realloc(b->p, cap);
        if (!p) { b->oom = 1; return 0; }
        b->p = p;
        b->cap = cap;
    }
    if (n) memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = 0;
    return 1;
}
static int buf_str(buf *b, const char *s) { return buf_add(b, s, strlen(s)); }
static void buf_free(buf *b) { free(b->p); b->p = NULL; b->n = b->cap = 0; b->oom = 0; }

static buf s_text;                /* the one text result                    */
static char s_error[1024] = "";   /* the last refusal, or ""                */
static buf s_messages;            /* the server's informational messages    */
static char s_empty[1] = "";

static int fail(const char *why)
{
    snprintf(s_error, sizeof s_error, "%s", why);
    return 0;
}
static void ok_clear(void) { s_error[0] = 0; }

static const char *text_result(buf *b)
{
    if (b->oom) { fail("out of memory"); return s_empty; }
    if (b->n > MSX_MAX_TEXT) {
        fail("this text is larger than 256 MB: read the result a part at a time with mssqlResultText");
        return s_empty;
    }
    return b->p ? b->p : s_empty;
}

/* ------------------------------------------------------------------ */
/* FreeTDS, loaded by name.                                            */
/* ------------------------------------------------------------------ */
#define MSX_SYMBOLS(X)   \
    X(dbinit)            \
    X(dbexit)            \
    X(dbversion)         \
    X(dberrhandle)       \
    X(dbmsghandle)       \
    X(dblogin)           \
    X(dbloginfree)       \
    X(dbsetlname)        \
    X(dbsetlbool)        \
    X(dbsetlshort)       \
    X(dbsetlversion)     \
    X(dbsetlogintime)    \
    X(dbsettime)         \
    X(tdsdbopen)         \
    X(dbclose)           \
    X(dbdead)            \
    X(dbuse)             \
    X(dbcmd)             \
    X(dbfreebuf)         \
    X(dbsqlexec)         \
    X(dbsqlsend)         \
    X(dbsqlok)           \
    X(dbresults)         \
    X(dbnumcols)         \
    X(dbcolname)         \
    X(dbcoltype)         \
    X(dbcoltypeinfo)     \
    X(dbtablecolinfo)    \
    X(dbcollen)          \
    X(dbnextrow)         \
    X(dbdata)            \
    X(dbdatlen)          \
    X(dbconvert)         \
    X(dbanydatecrack)    \
    X(dbcount)           \
    X(dbcancel)          \
    X(dbcanquery)        \
    X(dbiordesc)         \
    X(dbsetuserdata)     \
    X(dbgetuserdata)     \
    X(dbsetopt)          \
    X(dbsetinterrupt)

#define MSX_DECLARE(name) static __typeof__(name) *p_##name = NULL;
MSX_SYMBOLS(MSX_DECLARE)

#if defined(_WIN32)
    typedef HMODULE msx_lib;
#else
    typedef void *msx_lib;
#endif
static msx_lib s_lib = NULL;      /* the loaded FreeTDS, never unloaded    */
static int s_inited = 0;          /* dbinit has run                        */

#define MSX_PATH_MAX 4096

#if defined(_WIN32)
static wchar_t *widen(const char *utf8)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (!w) return NULL;
    if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, n) <= 0) { free(w); return NULL; }
    return w;
}
#endif

#if !defined(_WIN32) && defined(__linux__)
/* The path of the file mapped at ADDR, from /proc/self/maps ("start-end perms
 * offset dev inode   path"); 0 when no line holds it or the path is not
 * absolute. Read line by line with stdio: no allocation beyond the FILE. */
static int mapped_path(uintptr_t addr, char *out, size_t cap)
{
    FILE *f = fopen("/proc/self/maps", "r");
    if (!f) return 0;
    char line[MSX_PATH_MAX + 128];
    int found = 0;
    while (!found && fgets(line, sizeof line, f)) {
        unsigned long long lo = 0, hi = 0;
        int at = 0;
        if (sscanf(line, "%llx-%llx %*s %*s %*s %*s %n", &lo, &hi, &at) < 2 || at <= 0) continue;
        if ((unsigned long long)addr < lo || (unsigned long long)addr >= hi) continue;
        char *path = line + at;
        while (*path == ' ') path++;
        size_t len = strcspn(path, "\r\n");
        if (len == 0 || path[0] != '/' || len >= cap) break;
        memcpy(out, path, len);
        out[len] = 0;
        found = 1;
    }
    fclose(f);
    return found;
}
#endif

/* The folder this library was loaded from, UTF-8, no trailing separator. */
static int own_folder(char *out, size_t cap)
{
#if defined(_WIN32)
    HMODULE self = NULL;
    wchar_t wide[MSX_PATH_MAX];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(void *)&own_folder, &self))
        return 0;
    DWORD n = GetModuleFileNameW(self, wide, MSX_PATH_MAX);
    if (n == 0 || n >= MSX_PATH_MAX) return 0;
    while (n > 0 && wide[n - 1] != L'\\' && wide[n - 1] != L'/') n--;
    if (n == 0) return 0;
    wide[n - 1] = 0;
    return WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)cap, NULL, NULL) > 0;
#else
    Dl_info info;
    const char *name = NULL;
    if (dladdr((void *)&own_folder, &info) && info.dli_fname) name = info.dli_fname;
    #if defined(__linux__)
    /* Old bionic (Android 5 and 6, found by the emulator lane, 2026-12-01)
     * gives dli_fname as the name the library was ASKED for, "libmssqlxt.so"
     * with no folder, when it came in through DT_NEEDED or a bare dlopen.
     * The kernel's own map of the process always has the full path of the
     * file our code was mapped from, so it is asked when dladdr gave none. */
    char mapped[MSX_PATH_MAX];
    if (!name || !strchr(name, '/')) {
        if (mapped_path((uintptr_t)(void *)&own_folder, mapped, sizeof mapped)) name = mapped;
    }
    #endif
    if (!name) return 0;
    const char *slash = strrchr(name, '/');
    if (!slash) return 0;
    size_t n = (size_t)(slash - name);
    if (n == 0) n = 1;
    if (n >= cap) return 0;
    memcpy(out, name, n);
    out[n] = 0;
    return 1;
#endif
}

static msx_lib open_library(const char *path)
{
#if defined(_WIN32)
    wchar_t *w = widen(path);
    if (!w) return NULL;
    HMODULE h = LoadLibraryExW(w, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    free(w);
    return h;
#else
    /* RTLD_LOCAL: FreeTDS's names stay out of the process's namespace, and
     * it carries its own OpenSSL inside it, statically, with hidden names,
     * so it cannot bind to (or be bound by) another OpenSSL in the host. */
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
}

static void *find_symbol(msx_lib lib, const char *name)
{
#if defined(_WIN32)
    return (void *)GetProcAddress(lib, name);
#else
    return dlsym(lib, name);
#endif
}

/* The names FreeTDS's file may have, most likely first: the suite's tree
 * holds it under its bare name; Android's packager adds "lib". NEVER by bare
 * name alone: a system may carry another FreeTDS. */
#if defined(_WIN32)
    static const char *const k_names[] = { "freetds.dll", NULL };
    #define MSX_SEP "\\"
#elif defined(__APPLE__)
    static const char *const k_names[] = { "freetds.dylib", "libfreetds.dylib", NULL };
    #define MSX_SEP "/"
#else
    static const char *const k_names[] = { "freetds.so", "libfreetds.so", NULL };
    #define MSX_SEP "/"
#endif

static int resolve_all(msx_lib lib, const char **missing)
{
#define MSX_RESOLVE(name)                                            \
    p_##name = (__typeof__(name) *)find_symbol(lib, #name);          \
    if (!p_##name) { *missing = #name; return 0; }
    MSX_SYMBOLS(MSX_RESOLVE)
    return 1;
}

static void forget_all(void)
{
#define MSX_FORGET(name) p_##name = NULL;
    MSX_SYMBOLS(MSX_FORGET)
}

/* ------------------------------------------------------------------ */
/* DB-Library's two handlers. Each runs inside the call that caused    */
/* it, on this thread, and only writes text.                           */
/* ------------------------------------------------------------------ */
static int s_err_seen = 0;        /* an error arrived since the last reset */
static int s_srv_seen = 0;        /* ...and it was the server's own */
static int s_timeouts = 0;        /* SYBETIMEs since the last reset        */
static int s_logging_in = 0;      /* tdsdbopen is running                  */
static double s_call_ms = 0;      /* when the current call began, or its
                                     timeout last fired (monotonic ms)    */

static double now_ms(void)
{
#if defined(_WIN32)
    return (double)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
#endif
}
static char s_db_error[1024] = "";

static void reset_errors(void)
{
    s_err_seen = 0;
    s_srv_seen = 0;
    s_timeouts = 0;
    s_db_error[0] = 0;
    s_call_ms = now_ms();
}

/* query_timeout by the CLOCK. FreeTDS counts its timeout in one-second
 * polls and gives a poll back whenever it is interrupted by a signal
 * (net.c's tds_select: "FIXME this should be global maximun"), so in an
 * xTalk engine, whose timers interrupt it far more often than once a
 * second, query_timeout never fired at all (found on the Linux server
 * engine, 2026-12-02: a 2 s timeout let a 5 s WAITFOR finish). DB-Library
 * asks the interrupt check after every poll, interrupted or not; this one
 * answers "stop" once the connection's own query_timeout has passed since
 * the call began, and tds_select then reports the timeout as its own
 * count would have (SYBETIME, err_handler above). */
static int timeout_of(void *dbproc);   /* the connection's query_timeout, below */

static int chk_interrupt(void *dbproc)
{
    int t = timeout_of(dbproc);
    if (t <= 0 || s_logging_in) return 0;
    return now_ms() - s_call_ms >= (double)t * 1000.0;
}

static int hnd_interrupt(void *dbproc)
{
    (void)dbproc;
    return INT_CANCEL;
}

static int err_handler(DBPROCESS *dbproc, int severity, int dberr, int oserr,
                       char *dberrstr, char *oserrstr)
{
    (void)dbproc; (void)severity;
    /* A query that ran past query_timeout (SYBETIME, 20003). INT_CANCEL
     * there made FreeTDS close the SOCKET (tds_goodread: only
     * TDS_INT_TIMEOUT sends a cancel and keeps the connection), so the
     * first slow query killed its connection and the server rolled back
     * its open transaction, and the script read "DBPROCESS is dead"
     * (the 2026-12-01 audit, finding 5). INT_TIMEOUT cancels the query
     * and keeps the connection, but only the FIRST time in a call: a
     * server that does not answer the cancel either would hold the call
     * forever, so a second SYBETIME gives up on the connection, as
     * FreeTDS's own dblib/unittests/timeout.c does. While logging in,
     * INT_CANCEL as before, so login_timeout still ends a login. */
    if (dberr == 20003 && !s_logging_in) {        /* SYBETIME */
        s_timeouts++;
        if (s_timeouts == 1) {
            s_call_ms = now_ms();   /* the cancel gets a query_timeout of its own */
            snprintf(s_db_error, sizeof s_db_error,
                     "the query took longer than query_timeout and was cancelled "
                     "(the connection stays open)");
            s_err_seen = 1;
            s_srv_seen = 1;     /* nothing later says more about it */
            return INT_TIMEOUT;
        }
        snprintf(s_db_error, sizeof s_db_error,
                 "the query took longer than query_timeout and the server did not "
                 "answer its cancel: the connection was closed");
        s_err_seen = 1;
        s_srv_seen = 1;
        return INT_CANCEL;
    }
    /* The server's own error text arrives through the message handler
     * first; DB-Library then adds "General SQL Server error: Check messages
     * from the SQL Server", which says nothing. Keep the server's. */
    /* Any DB-Library error after a server error (a failed login answers
     * 18456 "Login failed for user" and then SYBEFCON) says less than the
     * server did, so the server's words win. */
    if (!s_srv_seen && !(dberr == 20018 && s_err_seen)) {   /* SYBESMSG */
        if (oserr && oserrstr && oserr != DBNOERR)
            snprintf(s_db_error, sizeof s_db_error, "%s (%s)", dberrstr ? dberrstr : "error",
                     oserrstr);
        else
            snprintf(s_db_error, sizeof s_db_error, "%s", dberrstr ? dberrstr : "error");
        s_err_seen = 1;
    }
    /* NEVER INT_EXIT: DB-Library would call exit(). */
    return INT_CANCEL;
}

static int msg_handler(DBPROCESS *dbproc, DBINT msgno, int msgstate, int severity,
                       char *msgtext, char *srvname, char *proc, int line)
{
    (void)dbproc; (void)msgstate; (void)srvname; (void)proc;
    if (!msgtext) return 0;
    /* 5701 and 5703 are "changed database context" and "changed language
     * setting", sent on every login: noise, not news. */
    if (msgno == 5701 || msgno == 5703) return 0;
    /* 3621 "The statement has been terminated." follows an error that
     * already says so. */
    if (msgno == 3621) return 0;
    if (severity > 10) {
        if (line > 0)
            snprintf(s_db_error, sizeof s_db_error, "%s (error %ld, line %d)", msgtext,
                     (long)msgno, line);
        else
            snprintf(s_db_error, sizeof s_db_error, "%s (error %ld)", msgtext, (long)msgno);
        s_err_seen = 1;
        s_srv_seen = 1;
    } else if (s_messages.n < 1024 * 1024) {
        /* PRINT and other informational messages, kept for msx_messages. */
        if (s_messages.n) buf_str(&s_messages, "\n");
        buf_str(&s_messages, msgtext);
    }
    return 0;
}

/* After a DB-Library call failed: say why, in the server's words if any. */
static int db_fail(const char *fallback)
{
    return fail(s_db_error[0] ? s_db_error : fallback);
}

static int ready(void)
{
    if (s_lib && s_inited) return 1;
    if (!s_lib) {
        char own[MSX_PATH_MAX];
        char path[MSX_PATH_MAX + 32];
        if (!own_folder(own, sizeof own)) own[0] = 0;
        msx_lib lib = NULL;
        if (own[0]) {
            for (int i = 0; k_names[i] && !lib; i++) {
                snprintf(path, sizeof path, "%s%s%s", own, MSX_SEP, k_names[i]);
                lib = open_library(path);
            }
        }
        if (!lib) {
            snprintf(s_error, sizeof s_error,
                     "the FreeTDS library (%s) was not found or could not be loaded in: %.300s",
                     k_names[0], own[0] ? own : "(the folder of mssqlxt could not be found)");
            return 0;
        }
        const char *missing = NULL;
        if (!resolve_all(lib, &missing)) {
            forget_all();
            snprintf(s_error, sizeof s_error,
                     "the FreeTDS library found has no %s: it is not the build mssqlxt was made for (%s)",
                     missing, MSX_FREETDS_PIN);
            return 0;
        }
        s_lib = lib;
    }
    if (p_dbinit() == FAIL) return fail("FreeTDS could not start (dbinit failed)");
    p_dberrhandle(err_handler);
    p_dbmsghandle(msg_handler);
    s_inited = 1;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Handles: kind << 28 | generation << 16 | slot + 1.                  */
/* ------------------------------------------------------------------ */
enum { K_CONN = 1, K_RESULT = 2, K_STMT = 3, K_RUN = 4 };

typedef struct slot { int kind; int gen; void *obj; } slot;
static slot *s_slots = NULL;
static int s_nslots = 0;

static int add_handle(int kind, void *obj)
{
    int i;
    for (i = 0; i < s_nslots; i++)
        if (!s_slots[i].obj && s_slots[i].gen < 0xFFF) break;
    if (i == s_nslots) {
        if (s_nslots >= MSX_MAX_SLOTS) return fail("too many open handles (4095): close some first");
        slot *n = (slot *)realloc(s_slots, (size_t)(s_nslots + 1) * sizeof(slot));
        if (!n) return fail("out of memory");
        s_slots = n;
        s_slots[s_nslots].kind = 0;
        s_slots[s_nslots].gen = 0;
        s_slots[s_nslots].obj = NULL;
        s_nslots++;
    }
    s_slots[i].gen++;
    s_slots[i].kind = kind;
    s_slots[i].obj = obj;
    return (kind << 28) | (s_slots[i].gen << 16) | (i + 1);
}

static const char *kind_name(int kind)
{
    switch (kind) {
    case K_CONN: return "connection";
    case K_RESULT: return "result";
    case K_STMT: return "statement";
    default: return "running query";
    }
}

static void *need(int kind, int h)
{
    int k = (h >> 28) & 0x7, gen = (h >> 16) & 0xFFF, i = (h & 0xFFFF) - 1;
    if (h <= 0 || k != kind || i < 0 || i >= s_nslots || s_slots[i].kind != kind ||
        s_slots[i].gen != gen || !s_slots[i].obj) {
        snprintf(s_error, sizeof s_error, "%d is not an open %s", h, kind_name(kind));
        return NULL;
    }
    return s_slots[i].obj;
}

static void drop_handle(int h)
{
    int i = (h & 0xFFFF) - 1;
    if (i >= 0 && i < s_nslots) s_slots[i].obj = NULL;
}

/* ------------------------------------------------------------------ */
/* The objects.                                                        */
/* ------------------------------------------------------------------ */
typedef struct conn { DBPROCESS *db; int running; int timeout; } conn;

static int timeout_of(void *dbproc)
{
    conn *c = (conn *)p_dbgetuserdata((DBPROCESS *)dbproc);
    return c ? c->timeout : 0;
}

typedef struct rset {
    int cols;
    char **names, **types;
    size_t rows, cap;
    char **cells;           /* rows * cols, NULL = SQL NULL              */
    int *lens;
} rset;

typedef struct result {
    int owner;              /* the connection's handle                   */
    rset *sets;
    int nsets, cur;
    double changed;         /* rows the statements changed, or -1       */
} result;

typedef struct param { int type; char *lit; } param;   /* 0 = unbound     */
typedef struct stmt { int owner; char *sql; param *ps; int nps; } stmt;

typedef struct run { int owner; int done; int failed; } run;

/* ------------------------------------------------------------------ */
/* Reading a value as text.                                            */
/* ------------------------------------------------------------------ */
static int is_binary(int t)
{
    return t == SYBBINARY || t == SYBVARBINARY || t == SYBIMAGE ||
           t == MSX_XSYBBINARY || t == MSX_XSYBVARBINARY;
}

static int is_text(int t)
{
    return t == SYBCHAR || t == SYBVARCHAR || t == SYBTEXT || t == MSX_XSYBCHAR ||
           t == MSX_XSYBVARCHAR || t == MSX_XSYBNCHAR || t == MSX_XSYBNVARCHAR ||
           t == SYBNTEXT || t == SYBNVARCHAR || t == MSX_SYBMSXML;
}

/* Read a number the way the server and every xTalk engine write one: with
 * a ".". strtod() honours LC_NUMERIC, and engines before OXT-Beyond's own
 * fix (LiveCode 9.6, OXT 9.7) leave it at the user's locale on Linux with
 * -ui and on a Mac started from a terminal: there "1.50" read as 1 with
 * ".50" left over, so mssqlResultNumber gave 0 for every decimal, money and
 * non-whole float, and number_text's round trip never held, so 0.1 came
 * back with 17 digits (the 2026-12-01 audit, finding 8). As oscxt's
 * strtod_c: parse in the "C" locale whatever the process's is. */
static double strtod_c(const char *s, char **end)
{
#if defined(_WIN32)
    static _locale_t c_loc = NULL;
    if (!c_loc) c_loc = _create_locale(LC_NUMERIC, "C");
    if (c_loc) return _strtod_l(s, end, c_loc);
    return strtod(s, end);
#else
    static locale_t c_loc = (locale_t)0;
    if (!c_loc) c_loc = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
    if (c_loc) {
        locale_t old = uselocale(c_loc);
        double v = strtod(s, end);
        if (old) uselocale(old);
        return v;
    }
    return strtod(s, end);
#endif
}

/* A double with a '.' whatever the locale, as short as round-trips. */
static void number_text(double d, char *out, size_t cap)
{
    if (isnan(d)) { snprintf(out, cap, "NaN"); return; }
    if (isinf(d)) { snprintf(out, cap, d > 0 ? "Infinity" : "-Infinity"); return; }
    for (int prec = 15; prec <= 17; prec++) {
        snprintf(out, cap, "%.*g", prec, d);
        for (char *c = out; *c; c++) if (*c == ',') *c = '.';
        if (strtod_c(out, NULL) == d) break;
    }
}

static int date_text(DBPROCESS *db, int type, const BYTE *data, char *out, size_t cap)
{
    DBDATEREC2 r;
    memset(&r, 0, sizeof r);
    if (p_dbanydatecrack(db, &r, type, data) == FAIL) return 0;
    int y = r.dateyear, mo = r.datemonth, d = r.datedmonth;   /* 1-based: tdsdbopen(..., 1) asks for MS rules */
    int h = r.datehour, mi = r.dateminute, s = r.datesecond;
    long ns = (long)r.datensecond;
    switch (type) {
    case SYBMSDATE:
        snprintf(out, cap, "%04d-%02d-%02d", y, mo, d);
        return 1;
    case SYBMSTIME:
        if (ns) snprintf(out, cap, "%02d:%02d:%02d.%07ld", h, mi, s, ns / 100);
        else snprintf(out, cap, "%02d:%02d:%02d", h, mi, s);
        break;
    default: {
        int n;
        if (ns) n = snprintf(out, cap, "%04d-%02d-%02d %02d:%02d:%02d.%07ld", y, mo, d, h, mi, s, ns / 100);
        else n = snprintf(out, cap, "%04d-%02d-%02d %02d:%02d:%02d", y, mo, d, h, mi, s);
        if (type == SYBMSDATETIMEOFFSET && n > 0 && (size_t)n < cap) {
            int tz = r.datetzone, sign = tz < 0 ? '-' : '+';
            if (tz < 0) tz = -tz;
            snprintf(out + n, cap - (size_t)n, " %c%02d:%02d", sign, tz / 60, tz % 60);
        }
        break;
    }
    }
    /* Seven digits of fraction, as SQL Server writes them, less the zeros
     * that say nothing: "12:00:00.5", not "12:00:00.5000000". */
    char *dot = strchr(out, '.');
    if (dot) {
        char *end = dot + 1;
        while (*end >= '0' && *end <= '9') end++;
        char *last = end;
        while (last > dot + 1 && last[-1] == '0') last--;
        if (last == dot + 1) last = dot;
        memmove(last, end, strlen(end) + 1);
    }
    return 1;
}

/* The text of column `c` of the current row, malloc'd, or NULL for SQL NULL.
 * *len is its length; *bad is set when it could not be read at all. */
static char *cell_text(DBPROCESS *db, int c, int *len, int *bad)
{
    BYTE *data = p_dbdata(db, c);
    DBINT n = p_dbdatlen(db, c);
    int t = p_dbcoltype(db, c);
    char tmp[128];
    *bad = 0;
    /* NULL is a NULL pointer, always (_dbcoldata: column_cur_size < 0);
     * an empty string or a zero-length max value has data and length 0. */
    if (!data) return NULL;
    if (n < 0) n = 0;
    if (is_text(t)) {
        char *s = (char *)malloc((size_t)n + 1);
        if (!s) { *bad = 1; return NULL; }
        memcpy(s, data, (size_t)n);
        s[n] = 0;
        *len = (int)n;
        return s;
    }
    if (is_binary(t)) {
        static const char hex[] = "0123456789ABCDEF";
        size_t m = 2 + (size_t)n * 2;
        char *s = (char *)malloc(m + 1);
        if (!s) { *bad = 1; return NULL; }
        s[0] = '0'; s[1] = 'x';
        for (DBINT i = 0; i < n; i++) {
            s[2 + i * 2] = hex[data[i] >> 4];
            s[3 + i * 2] = hex[data[i] & 15];
        }
        s[m] = 0;
        *len = (int)m;
        return s;
    }
    switch (t) {
    case SYBFLT8: case SYBREAL: case SYBFLTN: {
        double d = 0;
        if (n == 4) { float f; memcpy(&f, data, 4); d = f; }
        else memcpy(&d, data, sizeof d);
        number_text(d, tmp, sizeof tmp);
        break;
    }
    case SYBBIT: case SYBBITN:
        snprintf(tmp, sizeof tmp, "%s", data[0] ? "true" : "false");
        break;
    case SYBMSDATE: case SYBMSTIME: case SYBMSDATETIME2: case SYBMSDATETIMEOFFSET:
    case SYBDATETIME: case SYBDATETIME4: case SYBDATETIMN:
        if (!date_text(db, t, data, tmp, sizeof tmp)) { *bad = 1; return NULL; }
        break;
    default: {
        /* Integers, decimals, money, uniqueidentifier and the rest: DB-Library's
         * own conversion to text, which is exact for each of them. */
        DBINT got = p_dbconvert(db, t, data, n, SYBCHAR, (BYTE *)tmp, (DBINT)sizeof tmp - 1);
        if (got < 0) { *bad = 1; return NULL; }
        tmp[got] = 0;
        /* money and decimals arrive with spaces in front from some types */
        char *a = tmp;
        while (*a == ' ') a++;
        if (a != tmp) memmove(tmp, a, strlen(a) + 1);
        break;
    }
    }
    *len = (int)strlen(tmp);
    char *s = (char *)malloc((size_t)*len + 1);
    if (!s) { *bad = 1; return NULL; }
    memcpy(s, tmp, (size_t)*len + 1);
    return s;
}

static const char *type_name(DBPROCESS *db, int c, char *out, size_t cap)
{
    /* The server's own declaration ("nvarchar(50)", "decimal(10,2)",
     * "datetime2(7)") when FreeTDS can give it; dbcoltype() alone maps
     * nvarchar to char and varbinary to binary. */
    DBCOL2 col;
    memset(&col, 0, sizeof col);
    col.SizeOfStruct = sizeof col;
    if (p_dbtablecolinfo(db, c, (DBCOL *)&col) == SUCCEED && col.ServerTypeDeclaration[0]) {
        /* FreeTDS writes it upper case; sys.types names are lower. */
        snprintf(out, cap, "%s", (const char *)col.ServerTypeDeclaration);
        for (char *p = out; *p; p++)
            if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
        return out;
    }
    int t = p_dbcoltype(db, c);
    DBTYPEINFO *ti = p_dbcoltypeinfo(db, c);
    DBINT len = p_dbcollen(db, c);
    const char *n;
    switch (t) {
    case SYBINT1: n = "tinyint"; break;
    case SYBINT2: n = "smallint"; break;
    case SYBINT4: n = "int"; break;
    case SYBINT8: n = "bigint"; break;
    case SYBINTN:
        n = len == 1 ? "tinyint" : len == 2 ? "smallint" : len == 8 ? "bigint" : "int";
        break;
    case SYBFLT8: n = "float"; break;
    case SYBREAL: n = "real"; break;
    case SYBFLTN: n = len == 4 ? "real" : "float"; break;
    case SYBBIT: case SYBBITN: n = "bit"; break;
    case SYBMONEY: n = "money"; break;
    case SYBMONEY4: n = "smallmoney"; break;
    case SYBMONEYN: n = len == 4 ? "smallmoney" : "money"; break;
    case SYBDATETIME: n = "datetime"; break;
    case SYBDATETIME4: n = "smalldatetime"; break;
    case SYBDATETIMN: n = len == 4 ? "smalldatetime" : "datetime"; break;
    case SYBMSDATE: n = "date"; break;
    case SYBMSTIME: n = "time"; break;
    case SYBMSDATETIME2: n = "datetime2"; break;
    case SYBMSDATETIMEOFFSET: n = "datetimeoffset"; break;
    case MSX_SYBUNIQUE: n = "uniqueidentifier"; break;
    case SYBDECIMAL: case SYBNUMERIC:
        if (ti) snprintf(out, cap, "%s(%d,%d)", t == SYBDECIMAL ? "decimal" : "numeric",
                         (int)ti->precision, (int)ti->scale);
        else snprintf(out, cap, "decimal");
        return out;
    case SYBCHAR: case MSX_XSYBCHAR: n = "char"; break;
    case SYBVARCHAR: case MSX_XSYBVARCHAR: n = "varchar"; break;
    case MSX_XSYBNCHAR: n = "nchar"; break;
    case MSX_XSYBNVARCHAR: case SYBNVARCHAR: n = "nvarchar"; break;
    case SYBTEXT: n = "text"; break;
    case SYBNTEXT: n = "ntext"; break;
    case SYBBINARY: case MSX_XSYBBINARY: n = "binary"; break;
    case SYBVARBINARY: case MSX_XSYBVARBINARY: n = "varbinary"; break;
    case SYBIMAGE: n = "image"; break;
    case MSX_SYBMSXML: n = "xml"; break;
    default: {
        n = NULL;
        break;
    }
    }
    if (!n) snprintf(out, cap, "type %d", t);
    else snprintf(out, cap, "%s", n);
    return out;
}

static char *dup_str(const char *s)
{
    size_t n = strlen(s ? s : "");
    char *p = (char *)malloc(n + 1);
    if (p) memcpy(p, s ? s : "", n + 1);
    return p;
}

static void free_set(rset *s)
{
    for (size_t i = 0; i < s->rows * (size_t)s->cols; i++) free(s->cells[i]);
    free(s->cells);
    free(s->lens);
    for (int c = 0; c < s->cols; c++) {
        if (s->names) free(s->names[c]);
        if (s->types) free(s->types[c]);
    }
    free(s->names);
    free(s->types);
}

static void free_result(result *r)
{
    for (int i = 0; i < r->nsets; i++) free_set(&r->sets[i]);
    free(r->sets);
    free(r);
}

/* Reads EVERY answer of a batch whose dbsqlexec/dbsqlok has succeeded, into
 * a result (when `keep`), and drains it otherwise. Returns 1, or 0 after a
 * failure (s_error says why). The connection is left ready for the next
 * batch either way. */
static int read_answers(DBPROCESS *db, result *r)
{
    RETCODE rc;
    int failed = 0;
    while ((rc = p_dbresults(db)) != NO_MORE_RESULTS) {
        if (rc == FAIL) { failed = 1; break; }
        int cols = p_dbnumcols(db);
        DBINT cnt;
        if (cols <= 0) {
            cnt = p_dbcount(db);
            if (r && cnt >= 0) r->changed = (r->changed < 0 ? 0 : r->changed) + cnt;
            continue;
        }
        rset *s = NULL;
        if (r) {
            if (r->nsets >= MSX_MAX_SETS) {
                p_dbcanquery(db);
                continue;
            }
            rset *ns = (rset *)realloc(r->sets, (size_t)(r->nsets + 1) * sizeof(rset));
            if (!ns) { failed = 1; fail("out of memory"); p_dbcancel(db); break; }
            r->sets = ns;
            s = &r->sets[r->nsets++];
            memset(s, 0, sizeof *s);
            s->cols = cols;
            s->names = (char **)calloc((size_t)cols, sizeof(char *));
            s->types = (char **)calloc((size_t)cols, sizeof(char *));
            if (!s->names || !s->types) { failed = 1; fail("out of memory"); p_dbcancel(db); break; }
            for (int c = 1; c <= cols; c++) {
                char tn[300];
                s->names[c - 1] = dup_str(p_dbcolname(db, c));
                s->types[c - 1] = dup_str(type_name(db, c, tn, sizeof tn));
            }
        }
        STATUS st;
        while ((st = p_dbnextrow(db)) != NO_MORE_ROWS) {
            if (st == FAIL) { failed = 1; break; }
            if (st == BUF_FULL) { failed = 1; fail("DB-Library's row buffer is full"); break; }
            if (!s) continue;
            if (s->rows == s->cap) {
                size_t cap = s->cap ? s->cap * 2 : 64;
                char **cells = (char **)realloc(s->cells, cap * (size_t)cols * sizeof(char *));
                if (!cells) { failed = 1; fail("out of memory: this result does not fit"); break; }
                s->cells = cells;
                int *lens = (int *)realloc(s->lens, cap * (size_t)cols * sizeof(int));
                if (!lens) { failed = 1; fail("out of memory: this result does not fit"); break; }
                s->lens = lens;
                s->cap = cap;
            }
            size_t base = s->rows * (size_t)cols;
            for (int c = 1; c <= cols; c++) {
                int len = 0, bad = 0;
                s->cells[base + c - 1] = cell_text(db, c, &len, &bad);
                s->lens[base + c - 1] = len;
                if (bad) {
                    for (int k = 1; k < c; k++) free(s->cells[base + k - 1]);
                    failed = 1;
                    snprintf(s_error, sizeof s_error, "the value in column %d of row %lu could not be read",
                             c, (unsigned long)(s->rows + 1));
                    break;
                }
            }
            if (failed) break;
            s->rows++;
        }
        if (failed) { p_dbcancel(db); break; }
        cnt = p_dbcount(db);
        (void)cnt;
    }
    if (failed && !s_error[0]) db_fail("the query failed");
    if (failed && s_db_error[0] && strcmp(s_error, s_db_error) != 0 &&
        strncmp(s_error, "out of memory", 13) != 0)
        db_fail("the query failed");
    return !failed;
}

/* ------------------------------------------------------------------ */
/* The library.                                                        */
/* ------------------------------------------------------------------ */
LC_API int msx_abi_version(void) { return MSX_ABI_VERSION; }

LC_API const char *msx_library_version(void)
{
    buf_reset(&s_text);
    buf_str(&s_text, "mssqlxt ABI ");
    char n[16];
    snprintf(n, sizeof n, "%d", MSX_ABI_VERSION);
    buf_str(&s_text, n);
    buf_str(&s_text, "; ");
    if (ready()) {
        const char *v = p_dbversion();
        buf_str(&s_text, v ? v : "FreeTDS");
    } else {
        buf_str(&s_text, "FreeTDS not loaded");
    }
    return text_result(&s_text);
}

LC_API const char *msx_last_error(void) { return s_error; }

LC_API const char *msx_messages(void)
{
    buf_reset(&s_text);
    if (s_messages.p) buf_add(&s_text, s_messages.p, s_messages.n);
    buf_reset(&s_messages);
    return text_result(&s_text);
}

LC_API int msx_text_length(const char *p)
{
    if (p == s_text.p) return (int)s_text.n;
    if (p == s_error) return (int)strlen(s_error);
    return 0;
}

LC_API int msx_is_loaded(void)
{
    int ok = ready();
    if (ok) ok_clear();
    return ok;
}

/* ------------------------------------------------------------------ */
/* Connections.                                                        */
/* ------------------------------------------------------------------ */
static int next_line(const char **at, char *out, size_t cap)
{
    const char *p = *at;
    if (!*p) return 0;
    const char *e = p;
    while (*e && *e != '\n' && *e != '\r') e++;
    size_t n = (size_t)(e - p);
    if (n >= cap) n = cap - 1;
    memcpy(out, p, n);
    out[n] = 0;
    while (*e == '\n' || *e == '\r') e++;
    *at = e;
    return 1;
}

static void trim(char *s)
{
    char *a = s;
    while (*a == ' ' || *a == '\t') a++;
    if (a != s) memmove(s, a, strlen(a) + 1);
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = 0;
}

static int lower_eq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return 0;
    }
    return *a == *b;
}

/* Every setting has a name and a value; a bad one refuses the connection
 * with its name, rather than connecting in a way the caller did not ask. */
LC_API int msx_connect(const char *server, const char *user, const char *password,
                       const char *database, const char *options)
{
    if (!ready()) return 0;
    reset_errors();
    if (!server || !server[0]) return fail("no server named: give a host name or address, with \",port\" or \"\\instance\" if not the default");
    LOGINREC *login = p_dblogin();
    if (!login) return fail("out of memory");
    int ok = 1;
    char app[256] = "mssqlxt";
    int port = 0, login_timeout = 15, timeout = 0;
    const char *enc = "require";
    char enc_buf[32];
    char host[512];
    snprintf(host, sizeof host, "%s", server);

    /* "host,port" is how SQL Server tools write a port. */
    char *comma = strrchr(host, ',');
    if (comma) {
        char *end = NULL;
        long pn = strtol(comma + 1, &end, 10);
        if (!end || *end || pn <= 0 || pn > 65535) { p_dbloginfree(login); return fail("the port after the comma is not a number from 1 to 65535"); }
        port = (int)pn;
        *comma = 0;
    }

    const char *at = options ? options : "";
    char line[1024];
    int count = 0;
    while (ok && next_line(&at, line, sizeof line)) {
        trim(line);
        if (!line[0]) continue;
        if (++count > MSX_MAX_OPTIONS) { ok = fail("more than 64 settings"); break; }
        char *eq = strchr(line, '=');
        if (!eq) { snprintf(s_error, sizeof s_error, "the setting \"%.200s\" has no \"=\"", line); ok = 0; break; }
        *eq = 0;
        char *name = line, *value = eq + 1;
        trim(name);
        trim(value);
        if (lower_eq(name, "encrypt") || lower_eq(name, "encryption")) {
            if (lower_eq(value, "off") || lower_eq(value, "no") || lower_eq(value, "false")) enc = "off";
            else if (lower_eq(value, "request") || lower_eq(value, "optional")) enc = "request";
            else if (lower_eq(value, "require") || lower_eq(value, "yes") || lower_eq(value, "true") || lower_eq(value, "mandatory")) enc = "require";
            else if (lower_eq(value, "strict")) enc = "strict";
            else { snprintf(s_error, sizeof s_error, "encrypt must be off, request, require or strict, not \"%.100s\"", value); ok = 0; }
            if (ok) { snprintf(enc_buf, sizeof enc_buf, "%s", enc); enc = enc_buf; }
        } else if (lower_eq(name, "app") || lower_eq(name, "application")) {
            snprintf(app, sizeof app, "%s", value);
        } else if (lower_eq(name, "port")) {
            char *end = NULL;
            long pn = strtol(value, &end, 10);
            if (!end || *end || pn <= 0 || pn > 65535) { ok = fail("port must be a number from 1 to 65535"); }
            else port = (int)pn;
        } else if (lower_eq(name, "login_timeout") || lower_eq(name, "timeout") || lower_eq(name, "query_timeout")) {
            char *end = NULL;
            long sec = strtol(value, &end, 10);
            if (!end || *end || sec < 0 || sec > 86400) { snprintf(s_error, sizeof s_error, "%.64s must be a number of seconds from 0 to 86400", name); ok = 0; }
            else if (lower_eq(name, "login_timeout")) login_timeout = (int)sec;
            else timeout = (int)sec;
        } else if (lower_eq(name, "read_only") || lower_eq(name, "readonly")) {
            if (lower_eq(value, "true") || lower_eq(value, "yes") || lower_eq(value, "1"))
                p_dbsetlbool(login, 1, DBSETREADONLY);
        } else if (lower_eq(name, "language")) {
            if (p_dbsetlname(login, value, DBSETNATLANG) == FAIL) ok = fail("the language name is too long");
        } else {
            snprintf(s_error, sizeof s_error, "\"%.100s\" is not a setting mssqlxt knows (encrypt, port, login_timeout, query_timeout, app, read_only, language)", name);
            ok = 0;
        }
    }
    if (ok) {
        if (p_dbsetlname(login, user ? user : "", DBSETUSER) == FAIL ||
            p_dbsetlname(login, password ? password : "", DBSETPWD) == FAIL ||
            p_dbsetlname(login, app, DBSETAPP) == FAIL ||
            p_dbsetlname(login, "UTF-8", DBSETCHARSET) == FAIL ||
            p_dbsetlname(login, enc, DBSETENCRYPTION) == FAIL ||
            p_dbsetlversion(login, DBVERSION_74) == FAIL)
            ok = fail("a login setting was refused (a name or password longer than 512 bytes?)");
        if (ok && database && database[0] && p_dbsetlname(login, database, DBSETDBNAME) == FAIL)
            ok = fail("the database name is too long");
        if (ok && port && p_dbsetlshort(login, port, DBSETPORT) == FAIL)
            ok = fail("the port was refused");
        /* The server sends nvarchar as UTF-16; ask for it to arrive in the
         * client charset, UTF-8. */
        if (ok) p_dbsetlbool(login, 1, DBSETUTF16);
    }
    if (!ok) { p_dbloginfree(login); return 0; }

    /* query_timeout is THIS connection's (DBSETTIME below, after the
     * open). dbsettime() is process-wide: FreeTDS stores it and rewrites
     * the timeout of every open connection without DBSETTIME of its own,
     * so each connect, even a failed one, used to set every connection's
     * limit (the 2026-12-01 audit, finding 4). It is never called now.
     * With no login_timeout the login's reads took the query timeout
     * (FreeTDS's login.c); a query_timeout bounds the login in its place,
     * so that corner keeps its limit. */
    p_dbsetlogintime(login_timeout ? login_timeout : timeout);
    reset_errors();
    s_logging_in = 1;
    DBPROCESS *db = p_tdsdbopen(login, host, 1);
    s_logging_in = 0;
    p_dbloginfree(login);
    if (!db) return db_fail("could not connect to the server");
    if (timeout > 0) {
        char secs[16];
        snprintf(secs, sizeof secs, "%d", timeout);
        if (p_dbsetopt(db, DBSETTIME, secs, 0) == FAIL) {
            db_fail("query_timeout was refused");
            p_dbclose(db);
            return 0;
        }
    }
    /* Values up to 64 MB come back whole (the server's default is 4 KB for
     * text, ntext and image), and SQL Server's ANSI behaviours as its own
     * tools have them, so a query means what it means in SSMS. */
    p_dbcmd(db, "SET TEXTSIZE 67108864; SET ANSI_NULLS ON; SET ANSI_WARNINGS ON; "
                "SET ANSI_PADDING ON; SET CONCAT_NULL_YIELDS_NULL ON; SET QUOTED_IDENTIFIER ON; "
                "SET ARITHABORT ON; SET ANSI_NULL_DFLT_ON ON; SET XACT_ABORT OFF");
    if (p_dbsqlexec(db) == FAIL || !read_answers(db, NULL)) {
        db_fail("the connection's first settings were refused");
        p_dbclose(db);
        return 0;
    }
    conn *c = (conn *)calloc(1, sizeof(conn));
    if (!c) { p_dbclose(db); return fail("out of memory"); }
    c->db = db;
    c->timeout = timeout;
    p_dbsetuserdata(db, (BYTE *)c);
    p_dbsetinterrupt(db, chk_interrupt, hnd_interrupt);
    int h = add_handle(K_CONN, c);
    if (!h) { p_dbclose(db); free(c); return 0; }
    ok_clear();
    return h;
}

static void free_children(int connh)
{
    for (int i = 0; i < s_nslots; i++) {
        if (!s_slots[i].obj) continue;
        switch (s_slots[i].kind) {
        case K_RESULT:
            if (((result *)s_slots[i].obj)->owner == connh) { free_result((result *)s_slots[i].obj); s_slots[i].obj = NULL; }
            break;
        case K_STMT: {
            stmt *s = (stmt *)s_slots[i].obj;
            if (s->owner == connh) {
                for (int k = 0; k < s->nps; k++) free(s->ps[k].lit);
                free(s->ps); free(s->sql); free(s);
                s_slots[i].obj = NULL;
            }
            break;
        }
        case K_RUN:
            if (((run *)s_slots[i].obj)->owner == connh) { free(s_slots[i].obj); s_slots[i].obj = NULL; }
            break;
        default: break;
        }
    }
}

LC_API void msx_close(int h)
{
    conn *c = (conn *)need(K_CONN, h);
    if (!c) return;
    free_children(h);
    if (s_lib && c->db) p_dbclose(c->db);
    free(c);
    drop_handle(h);
    ok_clear();
}

LC_API int msx_close_all(void)
{
    int n = 0;
    for (int i = 0; i < s_nslots; i++) {
        if (s_slots[i].obj && s_slots[i].kind == K_CONN) {
            int h = (K_CONN << 28) | (s_slots[i].gen << 16) | (i + 1);
            msx_close(h);
            n++;
        }
    }
    ok_clear();
    return n;
}

LC_API int msx_open_count(void)
{
    int n = 0;
    for (int i = 0; i < s_nslots; i++)
        if (s_slots[i].obj && s_slots[i].kind == K_CONN) n++;
    return n;
}

LC_API int msx_is_open(int h)
{
    conn *c = (conn *)need(K_CONN, h);
    if (!c) return 0;
    ok_clear();
    return p_dbdead(c->db) ? 0 : 1;
}

/* A connection that is mid-query (msx_query_start) refuses another batch. */
static conn *usable(int h)
{
    conn *c = (conn *)need(K_CONN, h);
    if (!c) return NULL;
    if (c->running) { fail("this connection is running a query (mssqlQueryStart): finish or cancel it first"); return NULL; }
    if (p_dbdead(c->db)) { fail("the connection to the server was lost: close it and connect again"); return NULL; }
    return c;
}

/* Runs a batch and keeps (or drains) its answers. */
static result *run_batch(int h, conn *c, const char *sql, int keep)
{
    reset_errors();
    p_dbfreebuf(c->db);
    if (p_dbcmd(c->db, sql ? sql : "") == FAIL) { db_fail("the SQL could not be sent"); return NULL; }
    if (p_dbsqlexec(c->db) == FAIL) {
        db_fail("the SQL failed");
        read_answers(c->db, NULL);
        return NULL;
    }
    result *r = (result *)calloc(1, sizeof(result));
    if (!r) { fail("out of memory"); p_dbcancel(c->db); return NULL; }
    r->owner = h;
    r->changed = -1;
    if (!read_answers(c->db, keep ? r : NULL)) {
        free_result(r);
        return NULL;
    }
    return r;
}

LC_API double msx_execute(int h, const char *sql)
{
    conn *c = usable(h);
    if (!c) return -1;
    result *r = run_batch(h, c, sql, 1);
    if (!r) return -1;
    double changed = r->changed < 0 ? 0 : r->changed;
    free_result(r);
    ok_clear();
    return changed;
}

LC_API int msx_query(int h, const char *sql)
{
    conn *c = usable(h);
    if (!c) return 0;
    result *r = run_batch(h, c, sql, 1);
    if (!r) return 0;
    int rh = add_handle(K_RESULT, r);
    if (!rh) { free_result(r); return 0; }
    ok_clear();
    return rh;
}

/* ------------------------------------------------------------------ */
/* Results.                                                            */
/* ------------------------------------------------------------------ */
static rset *cur_set(int h, result **out)
{
    result *r = (result *)need(K_RESULT, h);
    if (!r) return NULL;
    if (out) *out = r;
    if (r->nsets == 0) return NULL;
    return &r->sets[r->cur];
}

/* One field as text for a table: a tab, return or line feed inside it
 * becomes a space, so the text always splits into what it shows. */
static void add_field(buf *b, const char *s, int len)
{
    for (int i = 0; i < len; i++) {
        char ch = s[i];
        if (ch == '\t' || ch == '\r' || ch == '\n') ch = ' ';
        buf_add(b, &ch, 1);
    }
}

static const char *set_text(rset *s, size_t first, size_t count, int flags)
{
    buf_reset(&s_text);
    buf_str(&s_text, "");
    if (!s) return text_result(&s_text);
    int lines = 0;
    if (flags & 1) {
        for (int c = 0; c < s->cols; c++) {
            if (c) buf_add(&s_text, "\t", 1);
            add_field(&s_text, s->names[c], (int)strlen(s->names[c]));
        }
        lines++;
    }
    size_t last = s->rows;
    if (first < 1) first = 1;
    if (count && first - 1 + count < last) last = first - 1 + count;
    for (size_t r = first; r <= last; r++) {
        if (lines++) buf_add(&s_text, "\n", 1);
        for (int c = 0; c < s->cols; c++) {
            if (c) buf_add(&s_text, "\t", 1);
            const char *v = s->cells[(r - 1) * (size_t)s->cols + (size_t)c];
            if (v) add_field(&s_text, v, s->lens[(r - 1) * (size_t)s->cols + (size_t)c]);
            else if (flags & 2) buf_add(&s_text, "NULL", 4);
        }
        if (s_text.oom || s_text.n > MSX_MAX_TEXT) break;
    }
    return text_result(&s_text);
}

LC_API const char *msx_query_text(int h, const char *sql, int flags)
{
    conn *c = usable(h);
    if (!c) return s_empty;
    result *r = run_batch(h, c, sql, 1);
    if (!r) return s_empty;
    /* The LAST result set with columns: a batch that sets things up and
     * then selects gives its select. */
    rset *s = r->nsets ? &r->sets[r->nsets - 1] : NULL;
    const char *t = set_text(s, 1, 0, flags);
    int refused = (t == s_empty && s_error[0]);
    free_result(r);
    if (!refused) ok_clear();
    return t;
}

LC_API int msx_result_set_count(int h)
{
    result *r = (result *)need(K_RESULT, h);
    if (!r) return 0;
    ok_clear();
    return r->nsets;
}

LC_API int msx_result_select(int h, int set)
{
    result *r = (result *)need(K_RESULT, h);
    if (!r) return 0;
    if (set < 1 || set > r->nsets) {
        snprintf(s_error, sizeof s_error, "this result has %d result set(s), not a set %d", r->nsets, set);
        return 0;
    }
    r->cur = set - 1;
    ok_clear();
    return 1;
}

LC_API double msx_result_row_count(int h)
{
    rset *s = cur_set(h, NULL);
    if (!s) return 0;
    ok_clear();
    return (double)s->rows;
}

LC_API int msx_result_column_count(int h)
{
    rset *s = cur_set(h, NULL);
    if (!s) return 0;
    ok_clear();
    return s->cols;
}

LC_API double msx_result_rows_changed(int h)
{
    result *r = (result *)need(K_RESULT, h);
    if (!r) return 0;
    ok_clear();
    return r->changed < 0 ? 0 : r->changed;
}

static const char *col_text(int h, int col, int which)
{
    rset *s = cur_set(h, NULL);
    if (!s) return s_empty;
    if (col < 1 || col > s->cols) {
        snprintf(s_error, sizeof s_error, "there is no column %d (the result has %d)", col, s->cols);
        return s_empty;
    }
    buf_reset(&s_text);
    buf_str(&s_text, which ? s->types[col - 1] : s->names[col - 1]);
    ok_clear();
    return text_result(&s_text);
}

LC_API const char *msx_result_column_name(int h, int col) { return col_text(h, col, 0); }
LC_API const char *msx_result_column_type(int h, int col) { return col_text(h, col, 1); }

static const char *cell(int h, int row, int col, int *len)
{
    rset *s = cur_set(h, NULL);
    if (!s) return NULL;
    if (row < 1 || (size_t)row > s->rows || col < 1 || col > s->cols) {
        snprintf(s_error, sizeof s_error, "there is no row %d, column %d (the result has %lu rows and %d columns)",
                 row, col, (unsigned long)s->rows, s->cols);
        return NULL;
    }
    size_t i = (size_t)(row - 1) * (size_t)s->cols + (size_t)(col - 1);
    ok_clear();
    if (len) *len = s->lens[i];
    return s->cells[i] ? s->cells[i] : s_empty;
}

LC_API const char *msx_result_value(int h, int row, int col)
{
    int len = 0;
    const char *v = cell(h, row, col, &len);
    buf_reset(&s_text);
    buf_str(&s_text, "");
    if (v) buf_add(&s_text, v, (size_t)len);
    return text_result(&s_text);
}

LC_API int msx_result_is_null(int h, int row, int col)
{
    rset *s = cur_set(h, NULL);
    if (!cell(h, row, col, NULL) || !s) return 0;
    return s->cells[(size_t)(row - 1) * (size_t)s->cols + (size_t)(col - 1)] == NULL;
}

LC_API double msx_result_number(int h, int row, int col)
{
    const char *v = cell(h, row, col, NULL);
    if (!v || !v[0]) return 0;
    if (strcmp(v, "true") == 0) return 1;
    char *end = NULL;
    double d = strtod_c(v, &end);
    return (end && *end == 0) ? d : 0;
}

LC_API const char *msx_result_text(int h, int first, int count, int flags)
{
    rset *s = cur_set(h, NULL);
    if (!s && s_error[0]) return s_empty;
    if (first < 1) first = 1;
    if (count < 0) count = 0;
    const char *t = set_text(s, (size_t)first, (size_t)count, flags);
    if (t != s_empty || !s_error[0]) ok_clear();
    return t;
}

LC_API void msx_result_free(int h)
{
    result *r = (result *)need(K_RESULT, h);
    if (!r) return;
    free_result(r);
    drop_handle(h);
    ok_clear();
}

/* ------------------------------------------------------------------ */
/* Quoting.                                                            */
/* ------------------------------------------------------------------ */
static void quote_into(buf *b, const char *s, char open, char close, int nprefix)
{
    if (nprefix) buf_add(b, "N", 1);
    buf_add(b, &open, 1);
    for (const char *p = s ? s : ""; *p; p++) {
        buf_add(b, p, 1);
        if (*p == close) buf_add(b, p, 1);
    }
    buf_add(b, &close, 1);
}

LC_API const char *msx_quote_text(const char *s)
{
    buf_reset(&s_text);
    quote_into(&s_text, s, '\'', '\'', 1);
    ok_clear();
    return text_result(&s_text);
}

LC_API const char *msx_quote_name(const char *s)
{
    buf_reset(&s_text);
    quote_into(&s_text, s, '[', ']', 0);
    ok_clear();
    return text_result(&s_text);
}

/* ------------------------------------------------------------------ */
/* Prepared statements: sp_executesql with literal values.             */
/* ------------------------------------------------------------------ */
enum { P_TEXT = 1, P_NUMBER, P_BOOL, P_NULL, P_BLOB };

LC_API int msx_prepare(int h, const char *sql)
{
    if (!usable(h)) return 0;
    if (!sql || !sql[0]) return fail("no SQL to prepare");
    stmt *s = (stmt *)calloc(1, sizeof(stmt));
    if (!s) return fail("out of memory");
    s->owner = h;
    s->sql = dup_str(sql);
    if (!s->sql) { free(s); return fail("out of memory"); }
    int sh = add_handle(K_STMT, s);
    if (!sh) { free(s->sql); free(s); return 0; }
    ok_clear();
    return sh;
}

static int set_param(int h, int index, int type, char *lit)
{
    stmt *s = (stmt *)need(K_STMT, h);
    if (!s) { free(lit); return 0; }
    if (index < 1 || index > MSX_MAX_PARAMS) {
        free(lit);
        snprintf(s_error, sizeof s_error, "a parameter number is from 1 to %d, not %d", MSX_MAX_PARAMS, index);
        return 0;
    }
    if (!lit) return fail("out of memory");
    if (index > s->nps) {
        param *n = (param *)realloc(s->ps, (size_t)index * sizeof(param));
        if (!n) { free(lit); return fail("out of memory"); }
        for (int i = s->nps; i < index; i++) { n[i].type = 0; n[i].lit = NULL; }
        s->ps = n;
        s->nps = index;
    }
    free(s->ps[index - 1].lit);
    s->ps[index - 1].type = type;
    s->ps[index - 1].lit = lit;
    ok_clear();
    return 1;
}

LC_API int msx_bind_text(int h, int index, const char *text)
{
    buf b = {0};
    quote_into(&b, text, '\'', '\'', 1);
    if (b.oom) { buf_free(&b); return fail("out of memory"); }
    return set_param(h, index, P_TEXT, b.p);
}

LC_API int msx_bind_number(int h, int index, double value)
{
    if (isnan(value) || isinf(value)) {
        if (!need(K_STMT, h)) return 0;
        return fail("SQL Server has no NaN or infinity: bind a NULL instead");
    }
    char tmp[64];
    number_text(value, tmp, sizeof tmp);
    return set_param(h, index, P_NUMBER, dup_str(tmp));
}

LC_API int msx_bind_boolean(int h, int index, int value)
{
    return set_param(h, index, P_BOOL, dup_str(value ? "1" : "0"));
}

LC_API int msx_bind_null(int h, int index)
{
    return set_param(h, index, P_NULL, dup_str("NULL"));
}

LC_API int msx_bind_blob(int h, int index, const unsigned char *data, int length)
{
    static const char hex[] = "0123456789ABCDEF";
    if (length < 0 || (length > 0 && !data)) {
        if (!need(K_STMT, h)) return 0;
        return fail("no data to bind");
    }
    if (length > MSX_MAX_VALUE) {
        if (!need(K_STMT, h)) return 0;
        return fail("binary data over 64 MB is not bound here");
    }
    char *lit = (char *)malloc(3 + (size_t)length * 2);
    if (!lit) return set_param(h, index, P_BLOB, NULL);
    lit[0] = '0'; lit[1] = 'x';
    for (int i = 0; i < length; i++) {
        lit[2 + i * 2] = hex[data[i] >> 4];
        lit[3 + i * 2] = hex[data[i] & 15];
    }
    lit[2 + (size_t)length * 2] = 0;
    return set_param(h, index, P_BLOB, lit);
}

LC_API int msx_clear_bindings(int h)
{
    stmt *s = (stmt *)need(K_STMT, h);
    if (!s) return 0;
    for (int i = 0; i < s->nps; i++) free(s->ps[i].lit);
    free(s->ps);
    s->ps = NULL;
    s->nps = 0;
    ok_clear();
    return 1;
}

LC_API int msx_stmt_param_count(int h)
{
    stmt *s = (stmt *)need(K_STMT, h);
    if (!s) return 0;
    ok_clear();
    return s->nps;
}

/* EXEC sp_executesql N'<sql>', N'@p1 nvarchar(max), ...', @p1 = ..., ... */
static char *stmt_batch(stmt *s)
{
    buf b = {0};
    if (s->nps == 0) {
        buf_str(&b, s->sql);
        if (b.oom) { buf_free(&b); fail("out of memory"); return NULL; }
        return b.p;
    }
    for (int i = 0; i < s->nps; i++) {
        if (!s->ps[i].type) {
            buf_free(&b);
            snprintf(s_error, sizeof s_error, "parameter @p%d has no value: bind it (or bind a NULL)", i + 1);
            return NULL;
        }
    }
    buf_str(&b, "EXEC sp_executesql ");
    quote_into(&b, s->sql, '\'', '\'', 1);
    buf_str(&b, ", N'");
    for (int i = 0; i < s->nps; i++) {
        char d[64];
        const char *t = "nvarchar(max)";
        switch (s->ps[i].type) {
        case P_NUMBER: t = "float"; break;
        case P_BOOL: t = "bit"; break;
        case P_BLOB: t = "varbinary(max)"; break;
        default: break;
        }
        snprintf(d, sizeof d, "%s@p%d %s", i ? ", " : "", i + 1, t);
        buf_str(&b, d);
    }
    buf_str(&b, "'");
    for (int i = 0; i < s->nps; i++) {
        char d[32];
        snprintf(d, sizeof d, ", @p%d = ", i + 1);
        buf_str(&b, d);
        buf_str(&b, s->ps[i].lit);
    }
    if (b.oom) { buf_free(&b); fail("out of memory"); return NULL; }
    return b.p;
}

static result *stmt_run(int h, int *connh)
{
    stmt *s = (stmt *)need(K_STMT, h);
    if (!s) return NULL;
    conn *c = usable(s->owner);
    if (!c) return NULL;
    char *sql = stmt_batch(s);
    if (!sql) return NULL;
    result *r = run_batch(s->owner, c, sql, 1);
    free(sql);
    if (connh) *connh = s->owner;
    return r;
}

LC_API int msx_stmt_query(int h)
{
    int owner = 0;
    result *r = stmt_run(h, &owner);
    if (!r) return 0;
    int rh = add_handle(K_RESULT, r);
    if (!rh) { free_result(r); return 0; }
    ok_clear();
    return rh;
}

LC_API double msx_stmt_execute(int h)
{
    result *r = stmt_run(h, NULL);
    if (!r) return -1;
    double changed = r->changed < 0 ? 0 : r->changed;
    free_result(r);
    ok_clear();
    return changed;
}

LC_API void msx_stmt_free(int h)
{
    stmt *s = (stmt *)need(K_STMT, h);
    if (!s) return;
    for (int i = 0; i < s->nps; i++) free(s->ps[i].lit);
    free(s->ps);
    free(s->sql);
    free(s);
    drop_handle(h);
    ok_clear();
}

/* ------------------------------------------------------------------ */
/* A long query, a step at a time.                                     */
/* ------------------------------------------------------------------ */
LC_API int msx_query_start(int h, const char *sql)
{
    conn *c = usable(h);
    if (!c) return 0;
    reset_errors();
    p_dbfreebuf(c->db);
    if (p_dbcmd(c->db, sql ? sql : "") == FAIL || p_dbsqlsend(c->db) == FAIL)
        return db_fail("the SQL could not be sent");
    run *r = (run *)calloc(1, sizeof(run));
    if (!r) { p_dbcancel(c->db); return fail("out of memory"); }
    r->owner = h;
    int rh = add_handle(K_RUN, r);
    if (!rh) { p_dbcancel(c->db); free(r); return 0; }
    c->running = rh;
    ok_clear();
    return rh;
}

/* 1 when the server has started answering, 0 while it has not, -1 on a
 * refusal. Waits on the socket at most `ms` milliseconds. */
LC_API int msx_query_step(int h, int ms)
{
    run *r = (run *)need(K_RUN, h);
    if (!r) return -1;
    if (r->done) { ok_clear(); return 1; }
    conn *c = (conn *)need(K_CONN, r->owner);
    if (!c) return -1;
    if (ms < 0) ms = 0;
    if (ms > 1000) ms = 1000;
    int fd = p_dbiordesc(c->db);
    if (fd < 0) return fail("the connection has no socket");
    fd_set rd;
    FD_ZERO(&rd);
#if defined(_WIN32)
    FD_SET((SOCKET)fd, &rd);
#else
    if (fd >= FD_SETSIZE) { r->done = 1; ok_clear(); return 1; }   /* cannot wait: read */
    FD_SET(fd, &rd);
#endif
    struct timeval tv;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    int n = select(fd + 1, &rd, NULL, NULL, &tv);
    if (n < 0) {
#if !defined(_WIN32)
        if (errno == EINTR) { ok_clear(); return 0; }
#endif
        return -1 + fail("waiting on the connection failed");
    }
    ok_clear();
    if (n == 0) return 0;
    r->done = 1;
    return 1;
}

static void end_run(run *r, int h)
{
    conn *c = (conn *)need(K_CONN, r->owner);
    if (c && c->running == h) c->running = 0;
    free(r);
    drop_handle(h);
}

/* The result of a query that has answered (or, called early, waits for it). */
LC_API int msx_query_finish(int h)
{
    run *r = (run *)need(K_RUN, h);
    if (!r) return 0;
    conn *c = (conn *)need(K_CONN, r->owner);
    int owner = r->owner;
    end_run(r, h);
    if (!c) return 0;
    reset_errors();
    if (p_dbsqlok(c->db) == FAIL) {
        db_fail("the query failed");
        read_answers(c->db, NULL);
        return 0;
    }
    result *res = (result *)calloc(1, sizeof(result));
    if (!res) { p_dbcancel(c->db); return fail("out of memory"); }
    res->owner = owner;
    res->changed = -1;
    if (!read_answers(c->db, res)) { free_result(res); return 0; }
    int rh = add_handle(K_RESULT, res);
    if (!rh) { free_result(res); return 0; }
    ok_clear();
    return rh;
}

LC_API void msx_query_cancel(int h)
{
    run *r = (run *)need(K_RUN, h);
    if (!r) return;
    conn *c = (conn *)need(K_CONN, r->owner);
    if (c) {
        reset_errors();
        p_dbcancel(c->db);
    }
    end_run(r, h);
    ok_clear();
}

/* Closes everything and lets FreeTDS go (it is loaded again on next use). */
LC_API void msx_shutdown(void)
{
    msx_close_all();
    for (int i = 0; i < s_nslots; i++) {
        if (!s_slots[i].obj) continue;
        if (s_slots[i].kind == K_RESULT) free_result((result *)s_slots[i].obj);
        else if (s_slots[i].kind == K_STMT) {
            stmt *s = (stmt *)s_slots[i].obj;
            for (int k = 0; k < s->nps; k++) free(s->ps[k].lit);
            free(s->ps); free(s->sql); free(s);
        } else free(s_slots[i].obj);
        s_slots[i].obj = NULL;
    }
    if (s_inited) p_dbexit();
    s_inited = 0;
    buf_free(&s_text);
    buf_free(&s_messages);
    ok_clear();
}
