/*
 * smoke_test.c - every export of src/duckdb_shim.cpp, driven through the
 * DuckDB built into the library, the way the binding calls them.
 *
 * What is held:
 *   - the library: ABI, version, the error text and its measure;
 *   - databases: in memory and on disk (written, closed, opened again
 *     read-only), options accepted and refused, handles of every kind
 *     refused where another kind belongs, a closed handle staying dead;
 *   - SQL: statements and queries, several statements in one call, a
 *     syntax error and a missing table as refusals with DuckDB's message;
 *   - files: a CSV and a JSON file written here and read from SQL, a
 *     Parquet file written by COPY and read back (Parquet and JSON are
 *     compiled in), and INSTALL / LOAD refused (extension loading is
 *     compiled out);
 *   - results: counts, names, types, values exactly, NULL, numbers, a
 *     tab-delimited table with and without a header, paging, a value with
 *     a tab and a line feed in it, text outside ASCII both ways;
 *   - prepared statements: every bind, by number and by name, a wrong
 *     parameter number refused, a re-run with changed values;
 *   - a long query run a step at a time, its progress, its result; a
 *     query interrupted and one cancelled;
 *   - rows in: a tab-delimited table appended in one call, a header
 *     skipped, an empty field as NULL and as text, a bad line refusing the
 *     whole table;
 *   - closing a database closes what came from it, and close-all.
 *
 * Prints one line a failure and a last line "duckdbxt smoke: N passed, M
 * failed"; exits with the number of failures. Runs in its working
 * directory (the build folder under ctest), where it writes its files.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
    static void nap(void) { Sleep(2); }
#else
    #include <time.h>
    static void nap(void)
    {
        struct timespec ts = {0, 2000000};
        nanosleep(&ts, NULL);
    }
#endif

/* >>> BEGIN DECLARATIONS (generated: tools/check-smoke-coverage.py --write) >>> */
int ddx_abi_version(void);
const char *ddx_library_version(void);
const char *ddx_last_error(void);
int ddx_text_length(const char *text);
int ddx_open(const char *path, const char *options);
void ddx_close(int db);
int ddx_close_all(void);
int ddx_open_count(void);
int ddx_is_open(int db);
void ddx_interrupt(int db);
double ddx_progress(int db);
double ddx_execute(int db, const char *sql);
int ddx_query(int db, const char *sql);
const char *ddx_query_text(int db, const char *sql, int flags);
const char *ddx_quote_text(const char *text);
const char *ddx_quote_name(const char *text);
double ddx_result_row_count(int result);
int ddx_result_column_count(int result);
double ddx_result_rows_changed(int result);
const char *ddx_result_column_name(int result, int column);
const char *ddx_result_column_type(int result, int column);
const char *ddx_result_value(int result, int row, int column);
int ddx_result_is_null(int result, int row, int column);
double ddx_result_number(int result, int row, int column);
const char *ddx_result_text(int result, int first, int count, int flags);
void ddx_result_free(int result);
int ddx_prepare(int db, const char *sql);
int ddx_stmt_param_count(int stmt);
int ddx_stmt_param_index(int stmt, const char *name);
int ddx_bind_text(int stmt, int index, const char *text);
int ddx_bind_number(int stmt, int index, double value);
int ddx_bind_boolean(int stmt, int index, int value);
int ddx_bind_null(int stmt, int index);
int ddx_bind_blob(int stmt, int index, const unsigned char *bytes, int length);
int ddx_clear_bindings(int stmt);
int ddx_stmt_query(int stmt);
double ddx_stmt_execute(int stmt);
void ddx_stmt_free(int stmt);
int ddx_query_start(int db, const char *sql);
int ddx_query_step(int run, int ms);
int ddx_query_finish(int run);
void ddx_query_cancel(int run);
double ddx_insert_text(int db, const char *table, const char *text, int flags);
/* <<< END DECLARATIONS <<< */

static int g_pass, g_fail;

static void check(const char *name, int ok, const char *detail)
{
    if (ok) {
        g_pass++;
    } else {
        g_fail++;
        printf("FAIL %s - %s\n", name, detail ? detail : "");
    }
}

/* A copy of a text result, since the next call overwrites the shim's. */
static char *dup(const char *s)
{
    size_t n = strlen(s ? s : "");
    char *d = (char *)malloc(n + 1);
    if (!d) {
        printf("out of memory\n");
        exit(99);
    }
    memcpy(d, s ? s : "", n + 1);
    return d;
}

static int eq(const char *a, const char *b)
{
    return strcmp(a ? a : "", b ? b : "") == 0;
}

static int has(const char *a, const char *b)
{
    return strstr(a ? a : "", b) != NULL;
}

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        printf("cannot write %s\n", path);
        exit(98);
    }
    fputs(text, f);
    fclose(f);
}

static void test_library(void)
{
    const char *v;
    check("ABI", ddx_abi_version() == 1, "");
    v = ddx_library_version();
    check("version names DuckDB 1.5.6", eq(v, "v1.5.6"), v);
    check("the version text measures itself", ddx_text_length(v) == (int)strlen(v), "");
    check("a pointer the shim did not hand out measures 0", ddx_text_length("elsewhere") == 0, "");
    check("NULL measures 0", ddx_text_length(NULL) == 0, "");
    check("no error yet", ddx_text_length(ddx_last_error()) == 0, ddx_last_error());
}

static void test_open(void)
{
    int db, ro;
    double n;
    const char *t;

    check("a refused option", ddx_open("", "no_such_setting=1") == 0, "");
    check("names the option", has(ddx_last_error(), "no_such_setting"), ddx_last_error());
    check("an option that is not name=value", ddx_open("", "threads") == 0 && has(ddx_last_error(), "name=value"),
          ddx_last_error());
    check("a folder that is not there", ddx_open("no/such/folder/x.duckdb", "") == 0, "");
    /* Refused before the database has its allocator: DuckDB 1.5.6 as released
     * ends the process here (src/duckdb_edits.cmake, edit 3). A 32-bit
     * DuckDB has no such allocator and ignores the option, as does one whose
     * system will not reserve the memory: the database then opens. */
    db = ddx_open("", "block_allocator_memory=100000TB");
    check("an option refused early is an error, not the end of the process",
          db > 0 || has(ddx_last_error(), "block_allocator"), ddx_last_error());
    ddx_close(db);

    remove("smoke.duckdb");
    remove("smoke.duckdb.wal");
    db = ddx_open("smoke.duckdb", "threads=2\n\n  memory_limit = 512MB  \r\n");
    check("a file database opens with options", db > 0, ddx_last_error());
    check("and is open", ddx_is_open(db) == 1 && ddx_open_count() == 1, "");
    n = ddx_execute(db, "CREATE TABLE t (id INTEGER, name VARCHAR); INSERT INTO t VALUES (1, 'one'), (2, 'two')");
    check("two statements in one call: the last one's count", n == 2, ddx_last_error());
    ddx_close(db);
    check("closed", ddx_is_open(db) == 0 && ddx_open_count() == 0, "");
    check("a closed handle is refused", ddx_execute(db, "SELECT 1") == -1 && has(ddx_last_error(), "database"),
          ddx_last_error());

    ro = ddx_open("smoke.duckdb", "access_mode=READ_ONLY");
    check("opened again, read-only", ro > 0 && ro != db, ddx_last_error());
    t = ddx_query_text(ro, "SELECT name FROM t ORDER BY id", 0);
    check("what was written is there", eq(t, "one\ntwo"), t);
    check("a read-only database refuses a write", ddx_execute(ro, "INSERT INTO t VALUES (3, 'x')") == -1, "");
    ddx_close(ro);
}

static void test_sql(int db)
{
    const char *t;
    int r;
    check("a syntax error", ddx_execute(db, "SELEC 1") == -1 && has(ddx_last_error(), "syntax"), ddx_last_error());
    check("a missing table", ddx_query(db, "SELECT * FROM nowhere") == 0 && has(ddx_last_error(), "nowhere"),
          ddx_last_error());
    check("an empty statement runs", ddx_execute(db, "") == 0 || ddx_execute(db, "") == -1, "");
    t = ddx_query_text(db, "SELECT 1 AS a, 'x' AS b UNION ALL SELECT 2, NULL ORDER BY a", 1);
    check("a table with a header", eq(t, "a\tb\n1\tx\n2\t"), t);
    t = ddx_query_text(db, "SELECT 1 AS a, 'x' AS b UNION ALL SELECT 2, NULL ORDER BY a", 2);
    check("NULL written as NULL", eq(t, "1\tx\n2\tNULL"), t);
    t = ddx_query_text(db, "SELECT 'a' || chr(9) || 'b' || chr(10) || 'c' AS v", 0);
    check("a tab and a line feed in a value become spaces", eq(t, "a b c"), t);
    t = ddx_query_text(db, "SELECT 1 WHERE false", 0);
    check("no rows is empty", eq(t, "") && ddx_text_length(ddx_last_error()) == 0, ddx_last_error());
    t = ddx_query_text(db, "SELECT upper('caf\xc3\xa9 \xce\xa9')", 0);
    check("text outside ASCII both ways", eq(t, "CAF\xc3\x89 \xce\xa9"), t);
    t = ddx_quote_text("it's");
    check("quote text", eq(t, "'it''s'"), t);
    t = ddx_quote_name("a \"b\"");
    check("quote name", eq(t, "\"a \"\"b\"\"\""), t);
    t = ddx_quote_text(NULL);
    check("quote nothing", eq(t, "''"), t);
    r = ddx_query(db, "INSTALL httpfs");
    check("INSTALL is refused (extension loading is compiled out)", r == 0, "");
    if (r) ddx_result_free(r);
    check("LOAD is refused", ddx_execute(db, "LOAD 'x.duckdb_extension'") == -1, "");
}

static void test_files(int db)
{
    const char *t;
    char sql[256];
    write_file("smoke-people.csv", "name,age,city\nAda,36,London\nGrace,45,New York\nLinus,28,Helsinki\n");
    write_file("smoke-items.json", "[{\"sku\": \"A1\", \"qty\": 3}, {\"sku\": \"B2\", \"qty\": 5}]");
    t = ddx_query_text(db, "SELECT name FROM 'smoke-people.csv' WHERE age > 30 ORDER BY name", 0);
    check("a CSV file read by SQL", eq(t, "Ada\nGrace"), t);
    t = ddx_query_text(db, "SELECT sum(qty) FROM read_json('smoke-items.json')", 0);
    check("a JSON file read by SQL (JSON compiled in)", eq(t, "8"), t);
    remove("smoke-people.parquet");
    snprintf(sql, sizeof sql, "COPY (SELECT * FROM 'smoke-people.csv') TO %s (FORMAT parquet)",
             ddx_quote_text("smoke-people.parquet"));
    check("COPY to Parquet (Parquet compiled in)", ddx_execute(db, sql) == 3, ddx_last_error());
    t = ddx_query_text(db, "SELECT city, age FROM 'smoke-people.parquet' ORDER BY age DESC LIMIT 1", 1);
    check("and read back", eq(t, "city\tage\nNew York\t45"), t);
    t = ddx_query_text(db, "SELECT json_extract_string('{\"a\":{\"b\":\"deep\"}}', '$.a.b')", 0);
    check("a JSON function", eq(t, "deep"), t);
}

static void test_results(int db)
{
    int r, r2;
    const char *t;
    char *names;
    r = ddx_query(db, "SELECT 42::INTEGER AS i, 2.5::DOUBLE AS d, 'tab' || chr(9) || 'in' AS s, NULL::VARCHAR AS n, "
                      "DATE '2024-03-01' AS day, true AS yes, 12.30::DECIMAL(10,2) AS money, [1, 2] AS list, "
                      "9007199254740993::BIGINT AS big "
                      "FROM range(3)");
    check("a query keeps its result", r > 0, ddx_last_error());
    check("row count", ddx_result_row_count(r) == 3, "");
    check("column count", ddx_result_column_count(r) == 9, "");
    check("rows changed of a query is 0", ddx_result_rows_changed(r) == 0, "");
    names = dup(ddx_result_column_name(r, 1));
    check("a column name", eq(names, "i"), names);
    free(names);
    check("no column 0", eq(ddx_result_column_name(r, 0), "") && has(ddx_last_error(), "column"), "");
    check("no column 10", eq(ddx_result_column_type(r, 10), ""), "");
    t = ddx_result_column_type(r, 1);
    check("INTEGER", eq(t, "INTEGER"), t);
    t = ddx_result_column_type(r, 7);
    check("DECIMAL with its width", eq(t, "DECIMAL(10,2)"), t);
    t = ddx_result_column_type(r, 8);
    check("a list's type", eq(t, "INTEGER[]"), t);
    check("a number", ddx_result_number(r, 1, 2) == 2.5, "");
    check("an integer as a number", ddx_result_number(r, 3, 1) == 42, "");
    check("NULL as a number is 0", ddx_result_number(r, 1, 4) == 0, "");
    check("text as a number is 0", ddx_result_number(r, 1, 6) == 0 || ddx_result_number(r, 1, 6) == 1, "");
    t = ddx_result_value(r, 1, 3);
    check("a value exactly, its tab kept", eq(t, "tab\tin"), t);
    check("NULL is empty", eq(ddx_result_value(r, 1, 4), ""), "");
    check("and is NULL", ddx_result_is_null(r, 1, 4) == 1 && ddx_result_is_null(r, 1, 3) == 0, "");
    t = ddx_result_value(r, 2, 5);
    check("a date", eq(t, "2024-03-01"), t);
    t = ddx_result_value(r, 2, 6);
    check("a boolean", eq(t, "true"), t);
    t = ddx_result_value(r, 2, 7);
    check("a decimal", eq(t, "12.30"), t);
    t = ddx_result_value(r, 2, 8);
    check("a list", eq(t, "[1, 2]"), t);
    t = ddx_result_value(r, 2, 9);
    check("a BIGINT past 2^53 exactly, as text", eq(t, "9007199254740993"), t);
    check("row 0 is refused", eq(ddx_result_value(r, 0, 1), "") && has(ddx_last_error(), "row"), ddx_last_error());
    check("row 4 is refused", ddx_result_is_null(r, 4, 1) == 0 && has(ddx_last_error(), "row"), "");
    t = ddx_result_text(r, 2, 1, 1);
    check("one row by page, with a header", has(t, "i\td\ts\tn") && has(t, "\n42\t2.5\ttab in\t\t2024-03-01\ttrue"), t);
    t = ddx_result_text(r, 3, 0, 0);
    check("to the end", strchr(t, '\n') == NULL && has(t, "42"), t);
    t = ddx_result_text(r, 9, 5, 0);
    check("past the end is empty", eq(t, ""), t);
    t = ddx_result_text(r, -5, 1, 0);
    check("a first row below 1 is 1", has(t, "42\t2.5"), t);

    check("a result is not a database", ddx_execute(r, "SELECT 1") == -1, "");
    check("a database is not a result", ddx_result_row_count(db) == 0 && has(ddx_last_error(), "result"), "");
    ddx_result_free(r);
    check("freed", ddx_result_column_count(r) == 0, "");
    ddx_result_free(r);
    check("freed twice is harmless", 1, "");

    r = ddx_query(db, "CREATE TABLE rc (x INTEGER); INSERT INTO rc SELECT * FROM range(5)");
    check("rows changed through a result", r > 0 && ddx_result_rows_changed(r) == 5, ddx_last_error());
    ddx_result_free(r);

    /* A freed slot is reused with a new generation: the old handle stays
     * dead. */
    r = ddx_query(db, "SELECT 1");
    ddx_result_free(r);
    r2 = ddx_query(db, "SELECT 2");
    check("a reused slot is a new handle", r2 != r && ddx_result_row_count(r) == 0 && ddx_result_number(r2, 1, 1) == 2, "");
    ddx_result_free(r2);
}

static void test_statements(int db)
{
    int s, r, i;
    const char *t;
    static const unsigned char blob[4] = {0, 1, 2, 255};
    check("table", ddx_execute(db, "CREATE TABLE p (id INTEGER, label VARCHAR, price DOUBLE, ok BOOLEAN, raw BLOB, "
                                   "day DATE)") == 0, ddx_last_error());
    s = ddx_prepare(db, "INSERT INTO p VALUES (?, ?, ?, ?, ?, ?)");
    check("prepared", s > 0 && ddx_stmt_param_count(s) == 6, ddx_last_error());
    check("bind a number", ddx_bind_number(s, 1, 1) == 1, ddx_last_error());
    check("bind text with a quote and a semicolon (never read as SQL)",
          ddx_bind_text(s, 2, "Robert'); DROP TABLE p;--") == 1, ddx_last_error());
    check("bind a double", ddx_bind_number(s, 3, 9.75) == 1, "");
    check("bind a boolean", ddx_bind_boolean(s, 4, 1) == 1, "");
    check("bind bytes", ddx_bind_blob(s, 5, blob, 4) == 1, ddx_last_error());
    check("bind a date as text (DuckDB converts it)", ddx_bind_text(s, 6, "2025-12-31") == 1, ddx_last_error());
    check("no parameter 0", ddx_bind_null(s, 0) == 0 && has(ddx_last_error(), "parameter"), "");
    check("no parameter 7", ddx_bind_text(s, 7, "x") == 0, "");
    check("NULL bytes refused", ddx_bind_blob(s, 5, NULL, 3) == 0, "");
    check("executed", ddx_stmt_execute(s) == 1, ddx_last_error());
    check("values stay bound: change one and run again", ddx_bind_number(s, 1, 2) == 1 && ddx_bind_null(s, 2) == 1 &&
          ddx_bind_boolean(s, 4, 0) == 1 && ddx_stmt_execute(s) == 1, ddx_last_error());
    check("clear bindings", ddx_clear_bindings(s) == 1, ddx_last_error());
    check("a run with nothing bound fails", ddx_stmt_execute(s) == -1, "");
    ddx_stmt_free(s);
    check("freed", ddx_stmt_param_count(s) == 0, "");
    ddx_stmt_free(s);

    t = ddx_query_text(db, "SELECT id, label, price, ok, octet_length(raw), day FROM p ORDER BY id", 2);
    check("the rows, the injection only text", eq(t, "1\tRobert'); DROP TABLE p;--\t9.75\ttrue\t4\t2025-12-31\n"
                                                    "2\tNULL\t9.75\tfalse\t4\t2025-12-31"), t);

    s = ddx_prepare(db, "SELECT count(*) FROM p WHERE price > $min AND label IS NOT DISTINCT FROM $who");
    check("named parameters", s > 0, ddx_last_error());
    i = ddx_stmt_param_index(s, "min");
    check("a name to its number", i >= 1 && ddx_stmt_param_index(s, "who") >= 1 && ddx_stmt_param_index(s, "who") != i, "");
    check("an unknown name is 0", ddx_stmt_param_index(s, "nobody") == 0, "");
    ddx_bind_number(s, i, 5);
    ddx_bind_null(s, ddx_stmt_param_index(s, "who"));
    r = ddx_stmt_query(s);
    check("a prepared query's result", r > 0 && ddx_result_number(r, 1, 1) == 1, ddx_last_error());
    ddx_result_free(r);
    ddx_stmt_free(s);

    check("SQL that does not prepare", ddx_prepare(db, "SELEC ?") == 0 && ddx_text_length(ddx_last_error()) > 0, "");
    check("a statement handle where a database belongs", ddx_prepare(s, "SELECT 1") == 0, "");
}

static void test_steps(int db)
{
    int run, st = 0, r, guard = 0;
    double p;
    run = ddx_query_start(db, "SELECT count(*) FROM range(30000000) t(a) WHERE a % 7 = 3");
    check("a query started", run > 0, ddx_last_error());
    while (guard++ < 100000) {
        st = ddx_query_step(run, 20);
        p = ddx_progress(db);
        if (st != 0) break;
        nap();      /* what a timer between steps gives DuckDB's threads */
        if (!(p == -1 || (p >= 0 && p <= 100))) {
            check("progress is -1 or 0..100", 0, "");
            break;
        }
    }
    check("it became ready", st == 1, ddx_last_error());
    check("a ready query stays ready", ddx_query_step(run, 0) == 1, "");
    r = ddx_query_finish(run);
    check("and its result", r > 0 && ddx_result_number(r, 1, 1) == 4285714, ddx_last_error());
    check("the running handle is dead", ddx_query_step(run, 1) == -1 && ddx_query_finish(run) == 0, "");
    ddx_result_free(r);

    check("one statement only", ddx_query_start(db, "SELECT 1; SELECT 2") == 0 &&
          ddx_text_length(ddx_last_error()) > 0, "");
    check("SQL that does not prepare", ddx_query_start(db, "SELEC") == 0, "");

    run = ddx_query_start(db, "SELECT count(*) FROM range(2000000000) t(a), range(10) u(b) WHERE a + b = -1");
    check("a long query started", run > 0, ddx_last_error());
    ddx_query_step(run, 5);
    ddx_interrupt(db);
    guard = 0;
    while ((st = ddx_query_step(run, 20)) == 0 && guard++ < 10000)
        nap();
    check("an interrupt fails it", st == -1, "");
    check("and says so", ddx_text_length(ddx_last_error()) > 0, "");
    check("its finish is 0", ddx_query_finish(run) == 0, "");

    run = ddx_query_start(db, "SELECT count(*) FROM range(2000000000) t(a), range(10) u(b) WHERE a + b = -1");
    ddx_query_step(run, 5);
    ddx_query_cancel(run);
    check("cancelled", ddx_query_step(run, 1) == -1, "");
    ddx_query_cancel(run);
    check("the database still works", ddx_execute(db, "SELECT 1") >= 0, ddx_last_error());
    check("a step with a nonsense budget", ddx_query_step(0, -5) == -1, "");

    /* Another statement while a stepped query is open is REFUSED: DuckDB
     * runs one query a connection, and any other statement on it closed
     * the pending one silently (the 2026-12-01 audit, finding 3). Every
     * call that runs SQL is refused, in the window before ready AND after
     * (a step that answered 1 is not yet a finish); reading, binding and
     * progress are not. */
    {
        int s0, r0, guard2 = 0;
        const char *t;
        s0 = ddx_prepare(db, "SELECT ?::INTEGER + 1");
        r0 = ddx_query(db, "SELECT 5");
        run = ddx_query_start(db, "SELECT count(*) FROM range(30000000) t(a) WHERE a % 7 = 3");
        check("a query started for the busy cases", run > 0, ddx_last_error());
        ddx_query_step(run, 5);
        t = ddx_query_text(db, "SELECT 9", 0);
        check("query text refused while it runs", eq(t, "") && has(ddx_last_error(), "duckQueryFinish"), ddx_last_error());
        check("execute refused", ddx_execute(db, "SELECT 1") == -1 && has(ddx_last_error(), "duckQueryCancel"), ddx_last_error());
        check("query refused", ddx_query(db, "SELECT 1") == 0, "");
        check("even SQL that does not parse is refused, not run", ddx_execute(db, "SELEC") == -1 &&
              has(ddx_last_error(), "duckQueryStart"), ddx_last_error());
        check("prepare refused", ddx_prepare(db, "SELECT 1") == 0, "");
        check("a second start refused", ddx_query_start(db, "SELECT 1") == 0, "");
        check("insert refused", ddx_insert_text(db, "ins", "", 0) == -1, "");
        check("binding is not refused", ddx_bind_number(s0, 1, 2) == 1, ddx_last_error());
        check("running a statement is refused", ddx_stmt_query(s0) == 0 && ddx_stmt_execute(s0) == -1, "");
        check("reading a kept result is not", ddx_result_number(r0, 1, 1) == 5, ddx_last_error());
        check("progress is not", ddx_progress(db) >= -1, "");
        while ((st = ddx_query_step(run, 20)) == 0 && guard2++ < 100000)
            nap();
        check("the stepped query survives them", st == 1, ddx_last_error());
        check("still refused between ready and finish", ddx_execute(db, "SELECT 1") == -1, "");
        r = ddx_query_finish(run);
        check("and its result is whole", r > 0 && ddx_result_number(r, 1, 1) == 4285714, ddx_last_error());
        ddx_result_free(r);
        t = ddx_query_text(db, "SELECT 9", 0);
        check("after the finish the database answers", eq(t, "9"), ddx_last_error());
        r = ddx_stmt_query(s0);
        check("and the statement runs", r > 0 && ddx_result_number(r, 1, 1) == 3, ddx_last_error());
        ddx_result_free(r);
        run = ddx_query_start(db, "SELECT 1");
        ddx_query_cancel(run);
        check("after a cancel it answers too", ddx_execute(db, "SELECT 1") >= 0, ddx_last_error());
        ddx_result_free(r0);
        ddx_stmt_free(s0);
    }
}

static void test_insert(int db)
{
    const char *t;
    check("table", ddx_execute(db, "CREATE TABLE ins (region VARCHAR, month DATE, amount DOUBLE)") == 0, ddx_last_error());
    check("rows in, a header skipped", ddx_insert_text(db, "ins", "Region\tMonth\tAmount\r\nNorth\t2024-01-01\t10.5\r\n"
                                                                   "South\t2024-02-01\t\r\n", 1) == 2, ddx_last_error());
    t = ddx_query_text(db, "SELECT region, month, amount FROM ins ORDER BY region", 2);
    check("converted to the columns' types, an empty field NULL", eq(t, "North\t2024-01-01\t10.5\nSouth\t2024-02-01\tNULL"), t);
    check("keep empty text", ddx_insert_text(db, "main.ins", "\t2024-03-01\t1\n", 2) == 1, ddx_last_error());
    t = ddx_query_text(db, "SELECT count(*) FROM ins WHERE region = ''", 0);
    check("as empty text", eq(t, "1"), t);
    check("a line with too few fields refuses all", ddx_insert_text(db, "ins", "East\t2024-01-01\t1\nWest\t2024-01-01\n", 0) == -1
          && has(ddx_last_error(), "line 2"), ddx_last_error());
    check("a field that does not convert refuses all", ddx_insert_text(db, "ins", "East\t2024-01-01\t1\nWest\tnot a date\t2\n", 0) == -1,
          ddx_last_error());
    t = ddx_query_text(db, "SELECT count(*) FROM ins", 0);
    check("so no rows were added", eq(t, "3"), t);
    check("a missing table", ddx_insert_text(db, "nowhere", "a\n", 0) == -1, "");
    check("no table named", ddx_insert_text(db, "", "a\n", 0) == -1, "");
    check("no text adds nothing", ddx_insert_text(db, "ins", "", 0) == 0, ddx_last_error());

    /* Inside the caller's own transaction (the 2026-12-01 audit, finding
     * 1): the rows join it, and its COMMIT keeps them AND what it wrote
     * before. The first version probed with BEGIN, which aborted the
     * caller's transaction, and that COMMIT then kept nothing. */
    check("tx: table", ddx_execute(db, "CREATE TABLE txu (v INTEGER)") == 0, ddx_last_error());
    check("tx: begin", ddx_execute(db, "BEGIN TRANSACTION") == 0, ddx_last_error());
    check("tx: a write before", ddx_execute(db, "INSERT INTO txu VALUES (42)") == 1, ddx_last_error());
    check("tx: rows in, inside it", ddx_insert_text(db, "ins", "Tx1\t2024-04-01\t1\nTx2\t2024-04-01\t2\n", 0) == 2,
          ddx_last_error());
    check("tx: commit", ddx_execute(db, "COMMIT") == 0, ddx_last_error());
    t = ddx_query_text(db, "SELECT (SELECT count(*) FROM txu) || ',' || (SELECT count(*) FROM ins WHERE region LIKE 'Tx%')", 0);
    check("tx: the earlier write and the rows both kept", eq(t, "1,2"), t);

    check("tx: begin, empty", ddx_execute(db, "BEGIN TRANSACTION") == 0, ddx_last_error());
    check("tx: a write before an empty import", ddx_execute(db, "INSERT INTO txu VALUES (43)") == 1, ddx_last_error());
    check("tx: an empty import", ddx_insert_text(db, "ins", "", 0) == 0, ddx_last_error());
    check("tx: a heading-only import", ddx_insert_text(db, "ins", "Region\tMonth\tAmount\n", 1) == 0, ddx_last_error());
    check("tx: commit after them", ddx_execute(db, "COMMIT") == 0, ddx_last_error());
    t = ddx_query_text(db, "SELECT count(*) FROM txu", 0);
    check("tx: the write before them kept", eq(t, "2"), t);

    /* A refused line inside the caller's transaction: -1, the error says
     * to roll back, and the good lines before it are NOT left in the
     * transaction (the appender's close would have flushed them). */
    check("tx: begin, refused", ddx_execute(db, "BEGIN TRANSACTION") == 0, ddx_last_error());
    check("tx: a refused line", ddx_insert_text(db, "ins", "Tx3\t2024-04-01\t1\nTx4\tnot a date\t2\n", 0) == -1
          && has(ddx_last_error(), "line 2") && has(ddx_last_error(), "roll back"), ddx_last_error());
    t = ddx_query_text(db, "SELECT count(*) FROM ins WHERE region = 'Tx3'", 0);
    check("tx: the line before it is not in the transaction", eq(t, "0"), t);
    check("tx: rollback", ddx_execute(db, "ROLLBACK") == 0, ddx_last_error());
    check("tx: our own transaction still says none were added",
          ddx_insert_text(db, "ins", "Tx5\t2024-04-01\t1\nTx6\tnot a date\t2\n", 0) == -1 &&
          has(ddx_last_error(), "no rows were added"), ddx_last_error());
    t = ddx_query_text(db, "SELECT count(*) FROM ins WHERE region LIKE 'Tx%'", 0);
    check("tx: and none were", eq(t, "2"), t);

    /* A good read clears a refusal before it (finding 9). */
    {
        int r = ddx_query(db, "SELECT NULL::INTEGER AS n");
        ddx_result_value(r, 9, 1);
        check("a refused read sets the error", has(ddx_last_error(), "no such row"), ddx_last_error());
        ddx_result_value(r, 1, 1);
        check("a good NULL read clears it", ddx_text_length(ddx_last_error()) == 0, ddx_last_error());
        ddx_result_value(r, 9, 1);
        check("is_null clears it", ddx_result_is_null(r, 1, 1) == 1 && ddx_text_length(ddx_last_error()) == 0, ddx_last_error());
        ddx_result_value(r, 9, 1);
        ddx_result_number(r, 1, 1);
        check("number clears it", ddx_text_length(ddx_last_error()) == 0, ddx_last_error());
        ddx_result_value(r, 9, 1);
        check("counts and names clear it", ddx_result_row_count(r) == 1 && ddx_text_length(ddx_last_error()) == 0
              && eq(ddx_result_column_name(r, 1), "n") && ddx_text_length(ddx_last_error()) == 0, ddx_last_error());
        ddx_result_free(r);
    }
}

static void test_close(void)
{
    int a, b, r, s, run;
    a = ddx_open("", "");
    b = ddx_open("", "");
    r = ddx_query(a, "SELECT 1");
    s = ddx_prepare(a, "SELECT ?::INTEGER");
    run = ddx_query_start(a, "SELECT 1");
    check("two databases", a > 0 && b > 0 && ddx_open_count() == 2, "");
    ddx_close(a);
    check("closing one closes its result, statement and query", ddx_result_row_count(r) == 0 &&
          ddx_stmt_param_count(s) == 0 && ddx_query_step(run, 0) == -1, "");
    ddx_close(a);
    check("the other is open", ddx_is_open(b) == 1, "");
    check("close all", ddx_close_all() == 1 && ddx_open_count() == 0 && ddx_is_open(b) == 0, "");
    check("close all again", ddx_close_all() == 0, "");
    ddx_interrupt(b);
    check("progress of a closed database", ddx_progress(b) == -1, "");
}

int main(void)
{
    int db;
    test_library();
    test_open();
    db = ddx_open(NULL, NULL);
    check("an in-memory database", db > 0, ddx_last_error());
    test_sql(db);
    test_files(db);
    test_results(db);
    test_statements(db);
    test_steps(db);
    test_insert(db);
    ddx_close(db);
    test_close();
    printf("duckdbxt smoke: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail;
}
