/*
 * duckdb_shim.cpp - the flat C ABI that src/duckdbxt.lcb binds, over the
 * DuckDB C API. Part of duckdbxt for OpenXTalk (OXT).
 *
 * DuckDB is built from source at a pinned commit (CMakeLists.txt) with the
 * core functions, Parquet and JSON compiled in, and linked STATICALLY into
 * this one library: duckdbxt.{so,dll,dylib}, exporting ddx_* and nothing
 * else (src/duckdbxt.map, the derived ld64 list, MSVC's dllexport).
 *
 * The shape every export keeps (the binding and the gates rely on it):
 *
 *   - Handles are positive ints: a KIND (database, result, statement,
 *     running query) in three bits, a generation above a slot index. A
 *     handle of the wrong kind, a closed one or 0 is refused: getters
 *     answer 0 or empty, actions do nothing and say so in ddx_last_error.
 *   - Rows, columns and parameters are numbered from 1 on this side too;
 *     DuckDB's are from 0 and the shim converts at the call.
 *   - A text result is a const char * into ONE buffer the shim owns (the
 *     next text call overwrites it), measured by ddx_text_length. The
 *     binding copies it at once; it is never a string the caller frees.
 *   - A count that can pass 2^31 (rows) crosses as a double.
 *   - Every export is wrapped in guard(): DuckDB is C++ and so is the
 *     shim, and nothing may throw across extern "C" (suite rule 2).
 *   - Nothing here starts a thread that reaches script or registers a
 *     callback (suite rule 1). DuckDB runs worker threads of its own for a
 *     query; they never call out of the library.
 */

#include <cstdint>
#include <cstring>
#include <cstdio>
#include <chrono>
#include <string>
#include <vector>
#include <new>

#include "duckdb.h"
/* Two of DuckDB's own C++ headers, from the same pinned tree the library is
 * built from: a result is read from the MaterializedQueryResult the C API
 * keeps inside duckdb_result (capi_internal.hpp's DuckDBResultData), not
 * through the C API's deprecated value readers. Those copy the whole result
 * a second time into C arrays and have no text at all for a LIST, STRUCT or
 * MAP (found by the smoke test: a list came back empty). Value::ToString is
 * what DuckDB's own shell prints. A pin bump that moves either header is a
 * compile error here, never a silent misread. */
#include "duckdb/main/capi/capi_internal.hpp"
#include "duckdb/main/materialized_query_result.hpp"
#include "duckdb/common/types/column/column_data_collection.hpp"

#if defined(_WIN32)
    #define LC_API extern "C" __declspec(dllexport)
#else
    #define LC_API extern "C" __attribute__((visibility("default")))
#endif

/* The binding's checkABI() holds the same number (tools/check-lcb-
 * signatures.py and the suite's check-binary-freshness.py compare them).
 * Bump it with ANY change to the exported surface. */
#define DDX_ABI_VERSION 1

/* Bounds. A text result larger than this is refused with a message that
 * names the paging call: a query that returns gigabytes as one script
 * string would take the engine's memory with it. */
#define DDX_MAX_TEXT     (256u * 1024u * 1024u)
#define DDX_MAX_SLOTS    65535
#define DDX_MAX_OPTIONS  64

namespace {

/* ---------------------------------------------------------------------
 * The one text buffer and the error text
 * ------------------------------------------------------------------- */
std::string g_text;
std::string g_error;

const char *set_text(const std::string &s)
{
    g_text = s;
    return g_text.c_str();
}

const char *empty_text()
{
    g_text.clear();
    return g_text.c_str();
}

void set_error(const std::string &s)
{
    g_error = s;
}

void clear_error()
{
    g_error.clear();
}

/* Every export runs inside this: a throw (bad_alloc from our own strings,
 * or anything DuckDB lets through) becomes the export's failure value and
 * an error text, never an unwinding across the C boundary. */
template <typename R, typename F>
R guard(R fail, F body)
{
    try {
        return body();
    } catch (const std::bad_alloc &) {
        try { set_error("out of memory"); } catch (...) {}
        return fail;
    } catch (const std::exception &e) {
        try { set_error(std::string("internal error: ") + e.what()); } catch (...) {}
        return fail;
    } catch (...) {
        try { set_error("internal error"); } catch (...) {}
        return fail;
    }
}

template <typename F>
void guard_void(F body)
{
    try {
        body();
    } catch (...) {
        try { set_error("internal error"); } catch (...) {}
    }
}

/* ---------------------------------------------------------------------
 * Handles: kind (3 bits) | generation (12 bits) | slot (16 bits)
 * ------------------------------------------------------------------- */
enum Kind { K_DB = 1, K_RESULT = 2, K_STMT = 3, K_RUN = 4 };

struct Db {
    duckdb_database db = nullptr;
    duckdb_connection con = nullptr;
};

/* A result: the C API's duckdb_result (which owns it), and a reader over
 * the materialized result inside it that keeps the chunk it last read, so
 * reading row after row fetches each chunk once. */
struct Result {
    duckdb_result r;
    int owner = 0;              /* the database handle it came from */
    bool live = false;
    duckdb::MaterializedQueryResult *mat = nullptr;
    std::vector<idx_t> starts;  /* the first row of each chunk */
    duckdb::DataChunk chunk;
    idx_t cached = (idx_t)-1;   /* which chunk is in `chunk` */
};

struct Stmt {
    duckdb_prepared_statement s = nullptr;
    int owner = 0;
};

struct Run {
    duckdb_prepared_statement s = nullptr;
    duckdb_pending_result p = nullptr;
    int owner = 0;
    int state = 0;              /* 0 running, 1 ready, -1 failed */
};

struct Slot {
    int gen = 0;
    void *obj = nullptr;
};

std::vector<Slot> g_slots[5];

int make_handle(Kind k, int slot, int gen)
{
    return (int)(((unsigned)k << 28) | ((unsigned)(gen & 0xFFF) << 16) | (unsigned)(slot + 1));
}

int add_handle(Kind k, void *obj)
{
    std::vector<Slot> &t = g_slots[k];
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i].obj == nullptr && t[i].gen < 0xFFF) {
            t[i].gen++;
            t[i].obj = obj;
            return make_handle(k, (int)i, t[i].gen);
        }
    }
    if (t.size() >= DDX_MAX_SLOTS) {
        set_error("too many open objects of this kind");
        return 0;
    }
    Slot s;
    s.gen = 1;
    s.obj = obj;
    t.push_back(s);
    return make_handle(k, (int)t.size() - 1, 1);
}

void *find_handle(Kind k, int h)
{
    if (h <= 0 || ((unsigned)h >> 28) != (unsigned)k)
        return nullptr;
    int slot = (h & 0xFFFF) - 1;
    int gen = (h >> 16) & 0xFFF;
    std::vector<Slot> &t = g_slots[k];
    if (slot < 0 || (size_t)slot >= t.size() || t[slot].gen != gen)
        return nullptr;
    return t[slot].obj;
}

void drop_handle(Kind k, int h)
{
    int slot = (h & 0xFFFF) - 1;
    std::vector<Slot> &t = g_slots[k];
    if (slot >= 0 && (size_t)slot < t.size())
        t[slot].obj = nullptr;
}

const char *kind_name(Kind k)
{
    switch (k) {
    case K_DB: return "database";
    case K_RESULT: return "result";
    case K_STMT: return "statement";
    case K_RUN: return "running query";
    }
    return "object";
}

template <typename T>
T *need(Kind k, int h)
{
    T *p = static_cast<T *>(find_handle(k, h));
    if (!p)
        set_error(std::string("not an open ") + kind_name(k) + " handle");
    return p;
}

/* ---------------------------------------------------------------------
 * Freeing, child first
 * ------------------------------------------------------------------- */
void free_result(int h)
{
    Result *r = static_cast<Result *>(find_handle(K_RESULT, h));
    if (!r)
        return;
    if (r->live)
        duckdb_destroy_result(&r->r);
    delete r;
    drop_handle(K_RESULT, h);
}

void free_stmt(int h)
{
    Stmt *s = static_cast<Stmt *>(find_handle(K_STMT, h));
    if (!s)
        return;
    duckdb_destroy_prepare(&s->s);
    delete s;
    drop_handle(K_STMT, h);
}

void free_run(int h)
{
    Run *r = static_cast<Run *>(find_handle(K_RUN, h));
    if (!r)
        return;
    /* A query freed while it still runs is stopped and run out first: a
     * pending result destroyed with work scheduled leaves DuckDB's executor
     * holding the database alive, and both leak (ASan, the smoke test's
     * close-with-a-running-query case). */
    if (r->p && r->state == 0) {
        Db *d = static_cast<Db *>(find_handle(K_DB, r->owner));
        if (d)
            duckdb_interrupt(d->con);
        duckdb_result res;
        duckdb_execute_pending(r->p, &res);
        duckdb_destroy_result(&res);
    }
    if (r->p)
        duckdb_destroy_pending(&r->p);
    if (r->s)
        duckdb_destroy_prepare(&r->s);
    delete r;
    drop_handle(K_RUN, h);
}

/* Every handle of kind k owned by database h, so closing a database
 * closes what it made: a statement outliving its connection is a
 * use-after-free in DuckDB. Results are materialised copies and could
 * outlive it, but one rule is easier to state: closing a database closes
 * everything that came from it. */
template <typename T>
std::vector<int> owned_by(Kind k, int db)
{
    std::vector<int> out;
    std::vector<Slot> &t = g_slots[k];
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i].obj && static_cast<T *>(t[i].obj)->owner == db)
            out.push_back(make_handle(k, (int)i, t[i].gen));
    }
    return out;
}

void close_db(int h)
{
    Db *d = static_cast<Db *>(find_handle(K_DB, h));
    if (!d)
        return;
    for (int c : owned_by<Run>(K_RUN, h)) free_run(c);
    for (int c : owned_by<Stmt>(K_STMT, h)) free_stmt(c);
    for (int c : owned_by<Result>(K_RESULT, h)) free_result(c);
    duckdb_disconnect(&d->con);
    duckdb_close(&d->db);
    delete d;
    drop_handle(K_DB, h);
}

/* True, with the error set, when database h has a query from
 * ddx_query_start that ddx_query_finish or ddx_query_cancel has not yet
 * taken. DuckDB runs one query at a time on a connection, and ANY other
 * statement on it (even one that fails to parse) silently closes the
 * pending one: the next step answered -1 with "closed pending query
 * result" and the report was lost, after the other call had waited for
 * the pipeline in flight (the 2026-12-01 audit, finding 3). So every call
 * that runs SQL on the connection asks this first, as mssqlxt refuses a
 * second query on a busy connection. Reading results, binding values,
 * duckProgress and duckInterrupt do not run SQL and are not refused. */
bool busy(int h)
{
    if (owned_by<Run>(K_RUN, h).empty())
        return false;
    set_error("this database is running a query from duckQueryStart: step it to the end "
              "and take its result with duckQueryFinish, or stop it with duckQueryCancel, "
              "before running another statement on it");
    return true;
}

/* ---------------------------------------------------------------------
 * Reading results
 * ------------------------------------------------------------------- */

/* The materialized result inside a C API result, or null (a streaming or
 * failed one, which this shim never makes). */
duckdb::MaterializedQueryResult *materialized(duckdb_result *r)
{
    auto *rd = static_cast<duckdb::DuckDBResultData *>(r->internal_data);
    if (!rd || !rd->result || rd->result->HasError() ||
        rd->result->type != duckdb::QueryResultType::MATERIALIZED_RESULT)
        return nullptr;
    return &rd->result->Cast<duckdb::MaterializedQueryResult>();
}

/* Readies res to read: its chunk table. False for a result it cannot
 * read. */
bool prepare_reader(Result *res)
{
    res->mat = materialized(&res->r);
    if (!res->mat)
        return false;
    auto &col = res->mat->Collection();
    idx_t n = col.ChunkCount();
    res->starts.clear();
    res->starts.reserve(n);
    idx_t at = 0;
    duckdb::DataChunk probe;
    probe.Initialize(duckdb::Allocator::DefaultAllocator(), col.Types());
    for (idx_t i = 0; i < n; i++) {
        res->starts.push_back(at);
        probe.Reset();
        col.FetchChunk(i, probe);
        at += probe.size();
    }
    res->chunk.Initialize(duckdb::Allocator::DefaultAllocator(), col.Types());
    return true;
}

idx_t row_count(Result *res)
{
    return res->mat ? res->mat->RowCount() : 0;
}

idx_t column_count(Result *res)
{
    return res->mat ? res->mat->ColumnCount() : 0;
}

/* The value at a 0-based row and column (both already in range). */
duckdb::Value value_at(Result *res, idx_t row, idx_t col)
{
    /* the chunk holding row: the last start not past it */
    size_t lo = 0, hi = res->starts.size();
    while (hi - lo > 1) {
        size_t mid = (lo + hi) / 2;
        if (res->starts[mid] <= row) lo = mid; else hi = mid;
    }
    if (res->cached != (idx_t)lo) {
        res->chunk.Reset();
        res->mat->Collection().FetchChunk(lo, res->chunk);
        res->cached = (idx_t)lo;
    }
    return res->chunk.GetValue(col, row - res->starts[lo]);
}

/* A value as one cell of a tab-delimited line: a tab, a return or a line
 * feed inside it becomes a space, so a table always splits the way it
 * looks. The exact text is ddx_result_value's. */
void append_cell(std::string &out, const std::string &v)
{
    for (char c : v)
        out.push_back((c == '\t' || c == '\r' || c == '\n') ? ' ' : c);
}

/* Rows [first, first+count) of a result (0-based here) as tab-delimited
 * text. flags 1: a first line of column names; flags 2: NULL written as
 * "NULL" (otherwise empty). */
bool table_text(Result *res, idx_t first, idx_t count, int flags, std::string &out)
{
    idx_t rows = row_count(res);
    idx_t cols = column_count(res);
    out.clear();
    if (flags & 1) {
        for (idx_t c = 0; c < cols; c++) {
            if (c) out.push_back('\t');
            append_cell(out, res->mat->names[c]);
        }
        out.push_back('\n');
    }
    idx_t end = first + count;
    if (end > rows || end < first)
        end = rows;
    for (idx_t row = first; row < end; row++) {
        for (idx_t c = 0; c < cols; c++) {
            if (c) out.push_back('\t');
            duckdb::Value v = value_at(res, row, c);
            if (v.IsNull()) {
                if (flags & 2) out += "NULL";
            } else {
                append_cell(out, v.ToString());
            }
        }
        out.push_back('\n');
        if (out.size() > DDX_MAX_TEXT) {
            set_error("the text of this result is larger than 256 MB: read it a part "
                      "at a time with ddx_result_text");
            out.clear();
            return false;
        }
    }
    /* No trailing line feed: the text splits into exactly its lines. */
    if (!out.empty() && out.back() == '\n')
        out.pop_back();
    return true;
}

/* Takes r (it is destroyed here if no handle can be made). */
int new_result(duckdb_result &r, int owner)
{
    Result *res = new Result();
    res->r = r;
    res->live = true;
    res->owner = owner;
    if (!prepare_reader(res)) {
        duckdb_destroy_result(&res->r);
        delete res;
        set_error("the result could not be read");
        return 0;
    }
    int h = add_handle(K_RESULT, res);
    if (!h) {
        duckdb_destroy_result(&res->r);
        delete res;
    }
    return h;
}

/* A cell, 1-based on the way in; false (and the error) when it is not one. */
bool cell(Result *res, int row, int col, idx_t &r0, idx_t &c0)
{
    if (row < 1 || (idx_t)row > row_count(res)) {
        set_error("no such row");
        return false;
    }
    if (col < 1 || (idx_t)col > column_count(res)) {
        set_error("no such column");
        return false;
    }
    r0 = (idx_t)(row - 1);
    c0 = (idx_t)(col - 1);
    return true;
}

double rows_changed(Result *res)
{
    if (!res->mat || res->mat->properties.return_type != duckdb::StatementReturnType::CHANGED_ROWS ||
        row_count(res) != 1 || column_count(res) != 1)
        return 0;
    duckdb::Value v = value_at(res, 0, 0);
    return v.IsNull() ? 0 : (double)v.GetValue<int64_t>();
}

bool param_ok(Stmt *s, int index)
{
    if (index < 1 || (idx_t)index > duckdb_nparams(s->s)) {
        set_error("no such parameter");
        return false;
    }
    return true;
}

int bind_result(duckdb_state st, Stmt *s)
{
    if (st == DuckDBError) {
        const char *e = duckdb_prepare_error(s->s);
        set_error(e && *e ? e : "the value could not be bound to that parameter");
        return 0;
    }
    clear_error();
    return 1;
}

std::string trim(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}

} /* namespace */

/* =======================================================================
 * The library
 * ===================================================================== */

LC_API int ddx_abi_version(void)
{
    return DDX_ABI_VERSION;
}

LC_API const char *ddx_library_version(void)
{
    return guard<const char *>("", [] {
        const char *v = duckdb_library_version();
        return set_text(v ? v : "");
    });
}

LC_API const char *ddx_last_error(void)
{
    return g_error.c_str();
}

/* The length in bytes of a text this shim handed out: the text buffer or
 * the error text. Any other pointer measures 0. */
LC_API int ddx_text_length(const char *text)
{
    if (text == nullptr)
        return 0;
    if (text == g_text.c_str())
        return (int)g_text.size();
    if (text == g_error.c_str())
        return (int)g_error.size();
    return 0;
}

/* =======================================================================
 * Databases
 * ===================================================================== */

/* Opens (creating it if need be) the database file at path, or an
 * in-memory one when path is empty. options: "name=value" lines, each a
 * DuckDB setting (threads, memory_limit, access_mode=READ_ONLY,
 * temp_directory, ...). */
LC_API int ddx_open(const char *path, const char *options)
{
    return guard(0, [&] {
        duckdb_config config = nullptr;
        if (duckdb_create_config(&config) == DuckDBError) {
            set_error("could not create a configuration");
            return 0;
        }
        /* Progress for ddx_progress, never printed to a console. */
        duckdb_set_config(config, "enable_progress_bar", "true");
        duckdb_set_config(config, "enable_progress_bar_print", "false");
        std::string opts = options ? options : "";
        size_t start = 0;
        int seen = 0;
        while (start <= opts.size()) {
            size_t nl = opts.find('\n', start);
            if (nl == std::string::npos) nl = opts.size();
            std::string line = trim(opts.substr(start, nl - start));
            start = nl + 1;
            if (line.empty())
                continue;
            if (++seen > DDX_MAX_OPTIONS) {
                duckdb_destroy_config(&config);
                set_error("too many options");
                return 0;
            }
            size_t eq = line.find('=');
            if (eq == std::string::npos) {
                duckdb_destroy_config(&config);
                set_error("an option is not name=value: " + line);
                return 0;
            }
            std::string name = trim(line.substr(0, eq));
            std::string value = trim(line.substr(eq + 1));
            if (duckdb_set_config(config, name.c_str(), value.c_str()) == DuckDBError) {
                duckdb_destroy_config(&config);
                set_error("DuckDB does not accept the option " + name + "=" + value);
                return 0;
            }
        }
        Db *d = new Db();
        char *err = nullptr;
        const char *p = (path && *path) ? path : nullptr;
        if (duckdb_open_ext(p, &d->db, config, &err) == DuckDBError) {
            set_error(err ? err : "the database could not be opened");
            if (err) duckdb_free(err);
            duckdb_destroy_config(&config);
            delete d;
            return 0;
        }
        duckdb_destroy_config(&config);
        if (duckdb_connect(d->db, &d->con) == DuckDBError) {
            duckdb_close(&d->db);
            delete d;
            set_error("could not connect to the database");
            return 0;
        }
        int h = add_handle(K_DB, d);
        if (!h) {
            duckdb_disconnect(&d->con);
            duckdb_close(&d->db);
            delete d;
            return 0;
        }
        clear_error();
        return h;
    });
}

LC_API void ddx_close(int db)
{
    guard_void([&] { close_db(db); });
}

/* Closes every open database (and everything each one made); returns how
 * many there were. */
LC_API int ddx_close_all(void)
{
    return guard(0, [] {
        int n = 0;
        std::vector<Slot> &t = g_slots[K_DB];
        for (size_t i = 0; i < t.size(); i++) {
            if (t[i].obj) {
                close_db(make_handle(K_DB, (int)i, t[i].gen));
                n++;
            }
        }
        return n;
    });
}

LC_API int ddx_open_count(void)
{
    return guard(0, [] {
        int n = 0;
        for (const Slot &s : g_slots[K_DB])
            if (s.obj) n++;
        return n;
    });
}

LC_API int ddx_is_open(int db)
{
    return find_handle(K_DB, db) ? 1 : 0;
}

/* Asks the query running on this database to stop. It stops at its next
 * check and its call answers an "INTERRUPT" error. */
LC_API void ddx_interrupt(int db)
{
    guard_void([&] {
        Db *d = need<Db>(K_DB, db);
        if (d) duckdb_interrupt(d->con);
    });
}

/* How far the running query of this database is, 0 to 100, or -1 when
 * DuckDB cannot tell (no query, or one it does not measure). */
LC_API double ddx_progress(int db)
{
    return guard(-1.0, [&] {
        Db *d = need<Db>(K_DB, db);
        if (!d) return -1.0;
        duckdb_query_progress_type p = duckdb_query_progress(d->con);
        return p.percentage < 0 ? -1.0 : p.percentage;
    });
}

/* =======================================================================
 * Running SQL
 * ===================================================================== */

/* Runs sql (one statement or several, separated by ";") and returns how
 * many rows the last one changed, or -1 if it failed. */
LC_API double ddx_execute(int db, const char *sql)
{
    return guard(-1.0, [&] {
        Db *d = need<Db>(K_DB, db);
        if (!d || busy(db)) return -1.0;
        duckdb_result r;
        if (duckdb_query(d->con, sql ? sql : "", &r) == DuckDBError) {
            const char *e = duckdb_result_error(&r);
            set_error(e ? e : "the statement failed");
            duckdb_destroy_result(&r);
            return -1.0;
        }
        double n = (double)duckdb_rows_changed(&r);
        duckdb_destroy_result(&r);
        clear_error();
        return n;
    });
}

/* Runs sql and returns a result handle (the result of its last
 * statement), or 0 if it failed. */
LC_API int ddx_query(int db, const char *sql)
{
    return guard(0, [&] {
        Db *d = need<Db>(K_DB, db);
        if (!d || busy(db)) return 0;
        duckdb_result r;
        if (duckdb_query(d->con, sql ? sql : "", &r) == DuckDBError) {
            const char *e = duckdb_result_error(&r);
            set_error(e ? e : "the query failed");
            duckdb_destroy_result(&r);
            return 0;
        }
        int h = new_result(r, db);
        if (h) clear_error();
        return h;
    });
}

/* Runs sql and returns its whole result as tab-delimited text, one line a
 * row. flags 1: a first line of column names; 2: NULL as "NULL". */
LC_API const char *ddx_query_text(int db, const char *sql, int flags)
{
    return guard<const char *>(empty_text(), [&] {
        Db *d = need<Db>(K_DB, db);
        if (!d || busy(db)) return empty_text();
        duckdb_result r;
        if (duckdb_query(d->con, sql ? sql : "", &r) == DuckDBError) {
            const char *e = duckdb_result_error(&r);
            set_error(e ? e : "the query failed");
            duckdb_destroy_result(&r);
            return empty_text();
        }
        Result res;
        res.r = r;
        std::string out;
        bool ok = prepare_reader(&res);
        if (!ok)
            set_error("the result could not be read");
        else
            ok = table_text(&res, 0, row_count(&res), flags, out);
        duckdb_destroy_result(&res.r);
        if (!ok) return empty_text();
        clear_error();
        return set_text(out);
    });
}

/* A text as an SQL string literal: in single quotes, each quote doubled.
 * For a file name or a value written into SQL by hand. */
LC_API const char *ddx_quote_text(const char *text)
{
    return guard<const char *>(empty_text(), [&] {
        std::string out = "'";
        for (const char *p = text ? text : ""; *p; p++) {
            if (*p == '\'') out.push_back('\'');
            out.push_back(*p);
        }
        out.push_back('\'');
        return set_text(out);
    });
}

/* A text as an SQL name (a table or column): in double quotes, each
 * double quote doubled. */
LC_API const char *ddx_quote_name(const char *text)
{
    return guard<const char *>(empty_text(), [&] {
        std::string out = "\"";
        for (const char *p = text ? text : ""; *p; p++) {
            if (*p == '"') out.push_back('"');
            out.push_back(*p);
        }
        out.push_back('"');
        return set_text(out);
    });
}

/* =======================================================================
 * Results
 * ===================================================================== */

LC_API double ddx_result_row_count(int result)
{
    return guard(0.0, [&] {
        Result *r = need<Result>(K_RESULT, result);
        if (!r) return 0.0;
        clear_error();
        return (double)row_count(r);
    });
}

LC_API int ddx_result_column_count(int result)
{
    return guard(0, [&] {
        Result *r = need<Result>(K_RESULT, result);
        if (!r) return 0;
        clear_error();
        return (int)column_count(r);
    });
}

LC_API double ddx_result_rows_changed(int result)
{
    return guard(0.0, [&] {
        Result *r = need<Result>(K_RESULT, result);
        if (!r) return 0.0;
        clear_error();
        return rows_changed(r);
    });
}

LC_API const char *ddx_result_column_name(int result, int column)
{
    return guard<const char *>(empty_text(), [&] {
        Result *r = need<Result>(K_RESULT, result);
        if (!r) return empty_text();
        if (column < 1 || (idx_t)column > column_count(r)) {
            set_error("no such column");
            return empty_text();
        }
        clear_error();
        return set_text(r->mat->names[(idx_t)(column - 1)]);
    });
}

/* DuckDB's name for a column's type: INTEGER, DECIMAL(10,2), VARCHAR,
 * INTEGER[] (a list), STRUCT(a INTEGER, ...), and so on. */
LC_API const char *ddx_result_column_type(int result, int column)
{
    return guard<const char *>(empty_text(), [&] {
        Result *r = need<Result>(K_RESULT, result);
        if (!r) return empty_text();
        if (column < 1 || (idx_t)column > column_count(r)) {
            set_error("no such column");
            return empty_text();
        }
        clear_error();
        return set_text(r->mat->types[(idx_t)(column - 1)].ToString());
    });
}

/* One value as text, exactly (tabs and line breaks kept); empty for NULL
 * (ddx_result_is_null tells the two apart). */
LC_API const char *ddx_result_value(int result, int row, int column)
{
    return guard<const char *>(empty_text(), [&] {
        Result *r = need<Result>(K_RESULT, result);
        idx_t r0, c0;
        if (!r || !cell(r, row, column, r0, c0)) return empty_text();
        duckdb::Value v = value_at(r, r0, c0);
        clear_error();
        if (v.IsNull()) return empty_text();
        return set_text(v.ToString());
    });
}

LC_API int ddx_result_is_null(int result, int row, int column)
{
    return guard(0, [&] {
        Result *r = need<Result>(K_RESULT, result);
        idx_t r0, c0;
        if (!r || !cell(r, row, column, r0, c0)) return 0;
        bool n = value_at(r, r0, c0).IsNull();
        clear_error();
        return n ? 1 : 0;
    });
}

/* One value as a number; 0 for NULL or for a value that is not one (a
 * boolean is 1 or 0, as DuckDB casts it). */
LC_API double ddx_result_number(int result, int row, int column)
{
    return guard(0.0, [&] {
        Result *r = need<Result>(K_RESULT, result);
        idx_t r0, c0;
        if (!r || !cell(r, row, column, r0, c0)) return 0.0;
        duckdb::Value v = value_at(r, r0, c0);
        clear_error();
        if (v.IsNull()) return 0.0;
        duckdb::Value d;
        if (!v.DefaultTryCastAs(duckdb::LogicalType::DOUBLE, d, nullptr) || d.IsNull())
            return 0.0;
        return d.GetValue<double>();
    });
}

/* Rows first .. first+count-1 (from 1) as tab-delimited text; flags as
 * ddx_query_text's. A count of 0 or less means "to the end". */
LC_API const char *ddx_result_text(int result, int first, int count, int flags)
{
    return guard<const char *>(empty_text(), [&] {
        Result *r = need<Result>(K_RESULT, result);
        if (!r) return empty_text();
        if (first < 1) first = 1;
        idx_t n = count > 0 ? (idx_t)count : row_count(r);
        std::string out;
        if (!table_text(r, (idx_t)(first - 1), n, flags, out)) return empty_text();
        clear_error();
        return set_text(out);
    });
}

LC_API void ddx_result_free(int result)
{
    guard_void([&] { free_result(result); });
}

/* =======================================================================
 * Prepared statements: SQL with ? or $name parameters, bound by value
 * ===================================================================== */

LC_API int ddx_prepare(int db, const char *sql)
{
    return guard(0, [&] {
        Db *d = need<Db>(K_DB, db);
        if (!d || busy(db)) return 0;
        Stmt *s = new Stmt();
        s->owner = db;
        if (duckdb_prepare(d->con, sql ? sql : "", &s->s) == DuckDBError) {
            const char *e = duckdb_prepare_error(s->s);
            set_error(e ? e : "the statement could not be prepared");
            duckdb_destroy_prepare(&s->s);
            delete s;
            return 0;
        }
        int h = add_handle(K_STMT, s);
        if (!h) {
            duckdb_destroy_prepare(&s->s);
            delete s;
            return 0;
        }
        clear_error();
        return h;
    });
}

LC_API int ddx_stmt_param_count(int stmt)
{
    return guard(0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        return s ? (int)duckdb_nparams(s->s) : 0;
    });
}

/* The number of the parameter called name ($name in the SQL), or 0. */
LC_API int ddx_stmt_param_index(int stmt, const char *name)
{
    return guard(0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        if (!s) return 0;
        idx_t i = 0;
        if (duckdb_bind_parameter_index(s->s, &i, name ? name : "") == DuckDBError) {
            set_error("no parameter of that name");
            return 0;
        }
        clear_error();
        return (int)i;
    });
}

LC_API int ddx_bind_text(int stmt, int index, const char *text)
{
    return guard(0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        if (!s || !param_ok(s, index)) return 0;
        return bind_result(duckdb_bind_varchar(s->s, (idx_t)index, text ? text : ""), s);
    });
}

LC_API int ddx_bind_number(int stmt, int index, double value)
{
    return guard(0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        if (!s || !param_ok(s, index)) return 0;
        return bind_result(duckdb_bind_double(s->s, (idx_t)index, value), s);
    });
}

LC_API int ddx_bind_boolean(int stmt, int index, int value)
{
    return guard(0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        if (!s || !param_ok(s, index)) return 0;
        return bind_result(duckdb_bind_boolean(s->s, (idx_t)index, value != 0), s);
    });
}

LC_API int ddx_bind_null(int stmt, int index)
{
    return guard(0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        if (!s || !param_ok(s, index)) return 0;
        return bind_result(duckdb_bind_null(s->s, (idx_t)index), s);
    });
}

LC_API int ddx_bind_blob(int stmt, int index, const unsigned char *bytes, int length)
{
    return guard(0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        if (!s || !param_ok(s, index)) return 0;
        if (length < 0 || (length > 0 && bytes == nullptr)) {
            set_error("no bytes to bind");
            return 0;
        }
        static const unsigned char none = 0;
        return bind_result(duckdb_bind_blob(s->s, (idx_t)index, length ? bytes : &none,
                                            (idx_t)length), s);
    });
}

LC_API int ddx_clear_bindings(int stmt)
{
    return guard(0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        if (!s) return 0;
        return bind_result(duckdb_clear_bindings(s->s), s);
    });
}

/* Runs the statement with its bound values; a result handle, or 0. */
LC_API int ddx_stmt_query(int stmt)
{
    return guard(0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        if (!s || busy(s->owner)) return 0;
        duckdb_result r;
        if (duckdb_execute_prepared(s->s, &r) == DuckDBError) {
            const char *e = duckdb_result_error(&r);
            set_error(e ? e : "the statement failed");
            duckdb_destroy_result(&r);
            return 0;
        }
        int h = new_result(r, s->owner);
        if (h) clear_error();
        return h;
    });
}

/* Runs the statement with its bound values; rows changed, or -1. */
LC_API double ddx_stmt_execute(int stmt)
{
    return guard(-1.0, [&] {
        Stmt *s = need<Stmt>(K_STMT, stmt);
        if (!s || busy(s->owner)) return -1.0;
        duckdb_result r;
        if (duckdb_execute_prepared(s->s, &r) == DuckDBError) {
            const char *e = duckdb_result_error(&r);
            set_error(e ? e : "the statement failed");
            duckdb_destroy_result(&r);
            return -1.0;
        }
        double n = (double)duckdb_rows_changed(&r);
        duckdb_destroy_result(&r);
        clear_error();
        return n;
    });
}

LC_API void ddx_stmt_free(int stmt)
{
    guard_void([&] { free_stmt(stmt); });
}

/* =======================================================================
 * A query run a step at a time, so a long one does not freeze a stack:
 * start it, call ddx_query_step from a timer until it answers 1 (or -1),
 * then take its result with ddx_query_finish.
 * ===================================================================== */

LC_API int ddx_query_start(int db, const char *sql)
{
    return guard(0, [&] {
        Db *d = need<Db>(K_DB, db);
        if (!d || busy(db)) return 0;
        Run *run = new Run();
        run->owner = db;
        if (duckdb_prepare(d->con, sql ? sql : "", &run->s) == DuckDBError) {
            const char *e = duckdb_prepare_error(run->s);
            set_error(e ? e : "the query could not be prepared");
            duckdb_destroy_prepare(&run->s);
            delete run;
            return 0;
        }
        if (duckdb_pending_prepared(run->s, &run->p) == DuckDBError) {
            const char *e = duckdb_pending_error(run->p);
            set_error(e ? e : "the query could not be started");
            duckdb_destroy_pending(&run->p);
            duckdb_destroy_prepare(&run->s);
            delete run;
            return 0;
        }
        int h = add_handle(K_RUN, run);
        if (!h) {
            duckdb_destroy_pending(&run->p);
            duckdb_destroy_prepare(&run->s);
            delete run;
            return 0;
        }
        clear_error();
        return h;
    });
}

/* Works on the query for about ms milliseconds (DuckDB's own threads keep
 * working between calls). Answers 0 still running, 1 ready for
 * ddx_query_finish, -1 failed (ddx_last_error says why). */
LC_API int ddx_query_step(int run, int ms)
{
    return guard(-1, [&] {
        Run *r = need<Run>(K_RUN, run);
        if (!r) return -1;
        if (r->state != 0) return r->state;
        if (ms < 0) ms = 0;
        if (ms > 1000) ms = 1000;
        auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        for (;;) {
            duckdb_pending_state st = duckdb_pending_execute_task(r->p);
            if (st == DUCKDB_PENDING_RESULT_READY) {
                r->state = 1;
                break;
            }
            if (st == DUCKDB_PENDING_ERROR) {
                const char *e = duckdb_pending_error(r->p);
                set_error(e ? e : "the query failed");
                r->state = -1;
                break;
            }
            /* NO_TASKS_AVAILABLE: the workers have it; come back later
             * rather than spin on the script's thread. */
            if (st == DUCKDB_PENDING_NO_TASKS_AVAILABLE)
                break;
            if (std::chrono::steady_clock::now() >= until)
                break;
        }
        return r->state;
    });
}

/* The result of a query that is ready (it waits for one that is not, so
 * call it after ddx_query_step answered 1). Frees the running query
 * either way; a result handle, or 0. */
LC_API int ddx_query_finish(int run)
{
    return guard(0, [&] {
        Run *r = need<Run>(K_RUN, run);
        if (!r) return 0;
        int owner = r->owner;
        if (r->state < 0) {
            free_run(run);
            return 0;
        }
        duckdb_result res;
        if (duckdb_execute_pending(r->p, &res) == DuckDBError) {
            const char *e = duckdb_result_error(&res);
            set_error(e ? e : "the query failed");
            duckdb_destroy_result(&res);
            free_run(run);
            return 0;
        }
        free_run(run);
        int h = new_result(res, owner);
        if (h) clear_error();
        return h;
    });
}

/* Stops and frees a running query (a no-op on one already finished). */
LC_API void ddx_query_cancel(int run)
{
    guard_void([&] {
        Run *r = static_cast<Run *>(find_handle(K_RUN, run));
        if (!r) return;
        Db *d = static_cast<Db *>(find_handle(K_DB, r->owner));
        if (d && r->state == 0) duckdb_interrupt(d->con);
        free_run(run);
    });
}

/* =======================================================================
 * Rows in: a tab-delimited table into an existing table, in one call
 * ===================================================================== */

/* Appends the lines of text (fields separated by tabs) to table (a name,
 * or schema.name) as rows; DuckDB converts each field to its column's
 * type. flags 1: the first line is a header and is skipped; 2: an empty
 * field is empty text, not NULL. All rows or none: the rows go in inside
 * a transaction of their own, or inside the caller's when one is open
 * (then a -1 leaves the rollback to the caller). Returns the rows added,
 * or -1. */
LC_API double ddx_insert_text(int db, const char *table, const char *text, int flags)
{
    return guard(-1.0, [&] {
        Db *d = need<Db>(K_DB, db);
        if (!d || busy(db)) return -1.0;
        std::string name = table ? table : "";
        std::string schema;
        size_t dot = name.find('.');
        if (dot != std::string::npos) {
            schema = name.substr(0, dot);
            name = name.substr(dot + 1);
        }
        if (name.empty()) {
            set_error("no table named");
            return -1.0;
        }
        duckdb_appender app = nullptr;
        if (duckdb_appender_create(d->con, schema.empty() ? nullptr : schema.c_str(),
                                   name.c_str(), &app) == DuckDBError) {
            const char *e = duckdb_appender_error(app);
            set_error(e ? e : "no such table");
            duckdb_appender_destroy(&app);
            return -1.0;
        }
        idx_t ncols = duckdb_appender_column_count(app);
        /* Whose transaction the rows go in. The first version PROBED with
         * BEGIN and read a failure as "the caller has one open"; in DuckDB
         * a failed statement inside a transaction aborts it, so the probe
         * aborted the caller's transaction, the append then failed, and
         * the caller's COMMIT reported success while DuckDB discarded
         * every write in it (silently, for an empty or heading-only text;
         * the 2026-12-01 audit, finding 1). Ask the connection instead: a
         * duckdb_connection IS a duckdb::Connection * (duckdb-c.cpp's
         * duckdb_connect, and its own duckdb_interrupt casts the same way).
         * The smoke test's transaction cases, run under ASan, are what
         * would catch a pin that changed that. */
        bool own_tx = reinterpret_cast<duckdb::Connection *>(d->con)->IsAutoCommit();
        if (own_tx) {
            duckdb_result tx;
            if (duckdb_query(d->con, "BEGIN TRANSACTION", &tx) == DuckDBError) {
                const char *e = duckdb_result_error(&tx);
                set_error(e ? e : "could not begin a transaction");
                duckdb_destroy_result(&tx);
                duckdb_appender_destroy(&app);
                return -1.0;
            }
            duckdb_destroy_result(&tx);
        }

        const char *p = text ? text : "";
        double added = 0;
        long line_no = 0;
        bool failed = false;
        std::string why;
        while (*p) {
            const char *eol = strchr(p, '\n');
            size_t len = eol ? (size_t)(eol - p) : strlen(p);
            std::string line(p, len);
            p += len + (eol ? 1 : 0);
            line_no++;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line_no == 1 && (flags & 1)) continue;
            if (line.empty() && !eol) break;      /* a final line feed */
            std::vector<std::string> fields;
            size_t s = 0;
            for (;;) {
                size_t tab = line.find('\t', s);
                fields.push_back(line.substr(s, tab == std::string::npos ? std::string::npos : tab - s));
                if (tab == std::string::npos) break;
                s = tab + 1;
            }
            if (fields.size() != ncols) {
                char b[160];
                snprintf(b, sizeof b, "line %ld has %u fields and the table has %u columns",
                         line_no, (unsigned)fields.size(), (unsigned)ncols);
                why = b;
                failed = true;
                break;
            }
            for (const std::string &f : fields) {
                duckdb_state st = (f.empty() && !(flags & 2))
                    ? duckdb_append_null(app)
                    : duckdb_append_varchar(app, f.c_str());
                if (st == DuckDBError) {
                    const char *e = duckdb_appender_error(app);
                    why = "line " + std::to_string(line_no) + ": " + (e ? e : "a field was refused");
                    failed = true;
                    break;
                }
            }
            if (failed) break;
            if (duckdb_appender_end_row(app) == DuckDBError) {
                const char *e = duckdb_appender_error(app);
                why = "line " + std::to_string(line_no) + ": " + (e ? e : "the row was refused");
                failed = true;
                break;
            }
            added++;
        }
        if (!failed && duckdb_appender_close(app) == DuckDBError) {
            const char *e = duckdb_appender_error(app);
            why = e ? e : "the rows could not be written";
            failed = true;
        }
        /* Destroying an appender CLOSES it, which flushes the rows it still
         * holds: after a refused line those are the good lines before it.
         * In our own transaction the ROLLBACK drops them anyway; in the
         * caller's they would stay and its COMMIT would keep half an
         * import. Clear them first. (Rows DuckDB already flushed on its
         * own, every 204800, stay in the caller's transaction: there a -1
         * means "roll back", and the error says so.) */
        if (failed)
            duckdb_appender_clear(app);
        duckdb_appender_destroy(&app);
        if (own_tx) {
            duckdb_result end;
            bool ended = duckdb_query(d->con, failed ? "ROLLBACK" : "COMMIT", &end) != DuckDBError;
            if (!ended && !failed) {
                const char *e = duckdb_result_error(&end);
                why = e ? e : "the rows could not be committed";
                failed = true;
            }
            duckdb_destroy_result(&end);
        }
        if (failed) {
            set_error(why + (own_tx ? " (no rows were added)"
                                    : " (roll back your transaction: rows before this one "
                                      "may be in it)"));
            return -1.0;
        }
        clear_error();
        return added;
    });
}
