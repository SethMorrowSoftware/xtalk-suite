/* mssqlxt smoke test: every export, offline first, then against a live
 * SQL Server when MSSQLXT_TEST_SERVER names one (for example
 * "127.0.0.1,1433", with MSSQLXT_TEST_USER and MSSQLXT_TEST_PASSWORD).
 * Without a server the live half prints a SKIP line and the test still
 * fails on anything the offline half finds; with MSSQLXT_REQUIRE_SERVER=1
 * a missing server is a failure, so a lane that starts one cannot pass
 * by not reaching it.
 *
 * Every text export returns a pointer the next call may overwrite, so each
 * is copied (dup) before the next call, as the binding's textOf() does. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* >>> BEGIN DECLARATIONS (generated: tools/check-smoke-coverage.py --write) >>> */
int msx_abi_version(void);
const char *msx_library_version(void);
const char *msx_last_error(void);
const char *msx_messages(void);
int msx_text_length(const char *p);
int msx_is_loaded(void);
int msx_connect(const char *server, const char *user, const char *password, const char *database, const char *options);
void msx_close(int h);
int msx_close_all(void);
int msx_open_count(void);
int msx_is_open(int h);
double msx_execute(int h, const char *sql);
int msx_query(int h, const char *sql);
const char *msx_query_text(int h, const char *sql, int flags);
int msx_result_set_count(int h);
int msx_result_select(int h, int set);
double msx_result_row_count(int h);
int msx_result_column_count(int h);
double msx_result_rows_changed(int h);
const char *msx_result_column_name(int h, int col);
const char *msx_result_column_type(int h, int col);
const char *msx_result_value(int h, int row, int col);
int msx_result_is_null(int h, int row, int col);
double msx_result_number(int h, int row, int col);
const char *msx_result_text(int h, int first, int count, int flags);
void msx_result_free(int h);
const char *msx_quote_text(const char *s);
const char *msx_quote_name(const char *s);
int msx_prepare(int h, const char *sql);
int msx_bind_text(int h, int index, const char *text);
int msx_bind_number(int h, int index, double value);
int msx_bind_boolean(int h, int index, int value);
int msx_bind_null(int h, int index);
int msx_bind_blob(int h, int index, const unsigned char *data, int length);
int msx_clear_bindings(int h);
int msx_stmt_param_count(int h);
int msx_stmt_query(int h);
double msx_stmt_execute(int h);
void msx_stmt_free(int h);
int msx_query_start(int h, const char *sql);
int msx_query_step(int h, int ms);
int msx_query_finish(int h);
void msx_query_cancel(int h);
void msx_shutdown(void);
/* <<< END DECLARATIONS <<< */

static int s_pass, s_fail;
static char s_dup[8][1 << 16];
static int s_dupi;

static const char *dup(const char *p)
{
    char *d = s_dup[s_dupi++ & 7];
    snprintf(d, sizeof s_dup[0], "%s", p ? p : "(null)");
    return d;
}

#define CHECK(cond, what) do { \
    if (cond) s_pass++; \
    else { s_fail++; printf("FAIL %s (line %d; last error: %s)\n", what, __LINE__, dup(msx_last_error())); } \
} while (0)

#define EQ(got, want, what) do { \
    const char *g_ = dup(got); \
    if (strcmp(g_, (want)) == 0) s_pass++; \
    else { s_fail++; printf("FAIL %s: got [%s], want [%s] (line %d; last error: %s)\n", what, g_, (want), __LINE__, dup(msx_last_error())); } \
} while (0)

static int has(const char *hay, const char *needle) { return hay && strstr(hay, needle) != NULL; }

static void offline(void)
{
    CHECK(msx_abi_version() == 1, "the ABI is 1");
    CHECK(msx_is_loaded() == 1, "FreeTDS loads from beside the shim");
    const char *v = dup(msx_library_version());
    EQ(v, "mssqlxt ABI 1; freetds v1.5.9", "the version names the ABI and the pinned FreeTDS");
    printf("version: %s\n", v);
    CHECK(msx_text_length(msx_library_version()) == (int)strlen(v), "msx_text_length measures the last text");
    CHECK(msx_text_length("not ours") == 0, "msx_text_length of a foreign pointer is 0");

    EQ(msx_quote_text("it's"), "N'it''s'", "quote text doubles a quote and adds N");
    EQ(msx_quote_text(""), "N''", "quote empty text");
    EQ(msx_quote_name("a]b"), "[a]]b]", "quote a name doubles a ]");
    EQ(msx_messages(), "", "no messages before any connection");

    CHECK(msx_connect("", "u", "p", "", "") == 0 && has(msx_last_error(), "no server"), "no server named is refused");
    CHECK(msx_connect("h,99999", "u", "p", "", "") == 0 && has(msx_last_error(), "port"), "a bad port after the comma is refused");
    CHECK(msx_connect("h", "u", "p", "", "encrypt=maybe") == 0 && has(msx_last_error(), "encrypt must be"), "a bad encrypt value is refused");
    CHECK(msx_connect("h", "u", "p", "", "colour=blue") == 0 && has(msx_last_error(), "is not a setting"), "an unknown setting is refused");
    CHECK(msx_connect("h", "u", "p", "", "port") == 0 && has(msx_last_error(), "has no"), "a setting with no = is refused");
    CHECK(msx_connect("h", "u", "p", "", "login_timeout=x") == 0 && has(msx_last_error(), "seconds"), "a bad timeout is refused");

    /* A refused connection: nothing listens on port 1 of the loopback. */
    CHECK(msx_connect("127.0.0.1,1", "u", "p", "", "login_timeout=3") == 0, "a connection nothing answers fails");
    CHECK(msx_last_error()[0] != 0, "and says why");
    printf("refused: %s\n", dup(msx_last_error()));

    /* Stale and wrong-kind handles are harmless no-ops (rule 4). */
    CHECK(msx_is_open(0) == 0, "handle 0 is not open");
    CHECK(msx_is_open(0x10010001) == 0 && has(msx_last_error(), "is not an open connection"), "a never-issued handle is refused");
    CHECK(msx_execute(12345, "select 1") == -1, "execute on a bad handle is -1");
    CHECK(msx_query(12345, "select 1") == 0, "query on a bad handle is 0");
    EQ(msx_query_text(12345, "select 1", 1), "", "query text on a bad handle is empty");
    CHECK(msx_result_set_count(0x20010001) == 0, "result calls on a bad handle");
    CHECK(msx_result_select(0x20010001, 1) == 0, "select on a bad handle");
    CHECK(msx_result_row_count(0x20010001) == 0, "row count on a bad handle");
    CHECK(msx_result_column_count(0x20010001) == 0, "column count on a bad handle");
    CHECK(msx_result_rows_changed(0x20010001) <= 0, "rows changed on a bad handle");
    EQ(msx_result_column_name(0x20010001, 1), "", "column name on a bad handle");
    EQ(msx_result_column_type(0x20010001, 1), "", "column type on a bad handle");
    EQ(msx_result_value(0x20010001, 1, 1), "", "value on a bad handle");
    CHECK(msx_result_is_null(0x20010001, 1, 1) == 0, "is null on a bad handle");
    CHECK(msx_result_number(0x20010001, 1, 1) == 0, "number on a bad handle");
    EQ(msx_result_text(0x20010001, 1, 0, 1), "", "result text on a bad handle");
    msx_result_free(0x20010001);
    CHECK(msx_prepare(12345, "select 1") == 0, "prepare on a bad handle");
    CHECK(msx_bind_text(0x30010001, 1, "x") == 0, "bind on a bad handle");
    CHECK(msx_bind_number(0x30010001, 1, 1) == 0, "bind number on a bad handle");
    CHECK(msx_bind_number(0x30010001, 1, NAN) == 0, "bind NaN on a bad handle");
    CHECK(msx_bind_boolean(0x30010001, 1, 1) == 0, "bind boolean on a bad handle");
    CHECK(msx_bind_null(0x30010001, 1) == 0, "bind null on a bad handle");
    CHECK(msx_bind_blob(0x30010001, 1, (const unsigned char *)"ab", 2) == 0, "bind blob on a bad handle");
    CHECK(msx_clear_bindings(0x30010001) == 0, "clear on a bad handle");
    CHECK(msx_stmt_param_count(0x30010001) == 0, "param count on a bad handle");
    CHECK(msx_stmt_query(0x30010001) == 0, "stmt query on a bad handle");
    CHECK(msx_stmt_execute(0x30010001) == -1, "stmt execute on a bad handle");
    msx_stmt_free(0x30010001);
    CHECK(msx_query_start(12345, "select 1") == 0, "query start on a bad handle");
    CHECK(msx_query_step(0x40010001, 0) == -1, "step on a bad handle");
    CHECK(msx_query_finish(0x40010001) == 0, "finish on a bad handle");
    msx_query_cancel(0x40010001);
    msx_close(12345);
    CHECK(msx_open_count() == 0, "nothing is open");
    CHECK(msx_close_all() == 0, "close all with nothing open");
}

static void live(const char *server, const char *user, const char *pass)
{
    int c = msx_connect(server, user, pass, "master", "encrypt=request\nlogin_timeout=20\napp=mssqlxt smoke");
    CHECK(c != 0, "connects to the test server");
    if (!c) return;
    CHECK(msx_is_open(c) == 1, "the connection is open");
    CHECK(msx_open_count() == 1, "one connection is open");

    /* encrypt=strict is TDS 8: TLS first, and the server's certificate checked
     * against OpenSSL's default trust store. The test server's certificate
     * is self-signed, so strict must refuse it: that is the check happening. */
    CHECK(msx_connect(server, user, pass, "", "encrypt=strict\nlogin_timeout=20") == 0,
          "strict refuses a server whose certificate is not trusted");

    /* A wrong password is refused with the server's own words. */
    CHECK(msx_connect(server, user, "not the password", "", "encrypt=request") == 0, "a wrong password is refused");
    CHECK(has(msx_last_error(), "Login failed"), "with the server's message");

    EQ(msx_query_text(c, "select 1 as a, N'h\xC3\xA9llo' as b", 1), "a\tb\n1\th\xC3\xA9llo", "query text with header and UTF-8");
    EQ(msx_query_text(c, "select 1 as a, null as b", 0), "1\t", "a NULL is empty");
    EQ(msx_query_text(c, "select 1 as a, null as b", 2), "1\tNULL", "or NULL with flag 2");
    EQ(msx_query_text(c, "select N'' as a, cast('' as nvarchar(max)) as b, 0x as c", 2), "\t\t0x", "empty is not NULL");
    EQ(msx_query_text(c, "select cast('2026-01-02' as date), cast('13:14:15.5' as time), cast('2026-01-02 03:04:05.123' as datetime), "
                         "cast('2026-01-02 03:04:05 +05:30' as datetimeoffset), cast('2026-01-02 03:04:00' as smalldatetime)", 0),
       "2026-01-02\t13:14:15.5\t2026-01-02 03:04:05.123\t2026-01-02 03:04:05 +05:30\t2026-01-02 03:04:00",
       "every date and time type");
    EQ(msx_query_text(c, "select cast(12.345 as money), cast(1 as tinyint), cast(-2 as smallint), cast(9007199254740993 as bigint), "
                         "cast(1.5 as real), cast(N'<a>x</a>' as xml)", 0),
       "12.3450\t1\t-2\t9007199254740993\t1.5\t<a>x</a>", "money, the integers, real and xml");
    EQ(msx_query_text(c, "select N'\xE2\x82\xAC\xF0\x90\x90\xB7' as e", 0), "\xE2\x82\xAC\xF0\x90\x90\xB7", "nvarchar outside the BMP comes back as UTF-8");

    CHECK(msx_execute(c, "if object_id('tempdb..#t') is not null drop table #t; "
                         "create table #t (id int primary key, name nvarchar(50), price decimal(10,2), "
                         "made datetime2, ok bit, data varbinary(10), u uniqueidentifier, f float)") == 0,
          "creates a temp table");
    double changed = msx_execute(c, "insert into #t values "
        "(1, N'one', 1.50, '2026-11-30T12:34:56.789', 1, 0x0102, 'A0EEBC99-9C0B-4EF8-BB6D-6BB9BD380A11', 0.1), "
        "(2, N'two\ttab', null, null, 0, null, null, -2.5e10)");
    CHECK(changed == 2, "inserting two rows changes 2");

    int r = msx_query(c, "select * from #t order by id; select count(*) as n from #t; print 'hello from print'");
    CHECK(r != 0, "a query of two sets");
    CHECK(msx_result_set_count(r) == 2, "two result sets");
    CHECK(msx_result_row_count(r) == 2, "two rows in the first");
    CHECK(msx_result_column_count(r) == 8, "eight columns");
    EQ(msx_result_column_name(r, 2), "name", "a column's name");
    EQ(msx_result_column_type(r, 1), "int", "int");
    EQ(msx_result_column_type(r, 2), "nvarchar(50)", "nvarchar, as declared");
    EQ(msx_result_column_type(r, 3), "decimal(10,2)", "decimal with precision and scale");
    EQ(msx_result_column_type(r, 4), "datetime2", "datetime2");
    EQ(msx_result_column_type(r, 5), "bit", "bit");
    EQ(msx_result_column_type(r, 6), "varbinary(10)", "varbinary");
    EQ(msx_result_column_type(r, 7), "uniqueidentifier", "uniqueidentifier");
    EQ(msx_result_column_type(r, 8), "float", "float");
    EQ(msx_result_value(r, 1, 3), "1.50", "a decimal keeps its scale");
    EQ(msx_result_value(r, 1, 4), "2026-11-30 12:34:56.789", "a datetime2 as ISO text, its trailing zeros dropped");
    EQ(msx_result_value(r, 1, 5), "true", "a bit is true");
    EQ(msx_result_value(r, 2, 5), "false", "or false");
    EQ(msx_result_value(r, 1, 6), "0x0102", "binary as 0x hex");
    EQ(msx_result_value(r, 1, 7), "A0EEBC99-9C0B-4EF8-BB6D-6BB9BD380A11", "a uniqueidentifier");
    EQ(msx_result_value(r, 1, 8), "0.1", "a float as short as round-trips");
    CHECK(msx_result_number(r, 2, 8) == -2.5e10, "a float as a number");
    CHECK(msx_result_number(r, 1, 3) == 1.5, "a decimal as a number");
    CHECK(msx_result_is_null(r, 2, 3) == 1 && msx_result_is_null(r, 1, 3) == 0, "NULL is told from a value");
    EQ(msx_result_value(r, 2, 2), "two\ttab", "a value keeps its tab");
    EQ(msx_result_value(r, 3, 1), "", "a row past the end is empty");
    CHECK(msx_last_error()[0] != 0, "and says so");
    EQ(msx_result_text(r, 2, 1, 0), "2\ttwo tab\t\t\tfalse\t\t\t-25000000000", "result text, a tab in a value becomes a space");
    CHECK(msx_result_select(r, 2) == 1, "selects the second set");
    EQ(msx_result_value(r, 1, 1), "2", "count(*)");
    CHECK(msx_result_select(r, 3) == 0, "a third set is refused");
    EQ(msx_messages(), "hello from print", "PRINT text is a message");
    EQ(msx_messages(), "", "read once");
    msx_result_free(r);
    CHECK(msx_result_row_count(r) == 0 && has(msx_last_error(), "is not an open result"), "a freed result is stale");

    /* Errors: a server error refuses with its text; the connection lives on. */
    CHECK(msx_execute(c, "select * from no_such_table") == -1, "a bad table is refused");
    CHECK(has(msx_last_error(), "no_such_table"), "naming it");
    CHECK(msx_execute(c, "raiserror('custom %d', 16, 1, 42)") == -1 && has(msx_last_error(), "custom 42"), "raiserror is an error");
    CHECK(msx_is_open(c) == 1, "the connection survives an error");
    EQ(msx_query_text(c, "select 2", 0), "2", "and is usable");

    /* Prepared statements. */
    int s = msx_prepare(c, "select @p1 as t, @p2 + 1 as n, @p3 as b, @p4 as z, @p5 as bin");
    CHECK(s != 0, "prepare");
    CHECK(msx_bind_text(s, 1, "O'Brien \xC3\xA9") == 1, "bind text");
    CHECK(msx_bind_number(s, 2, 41.5) == 1, "bind number");
    CHECK(msx_bind_boolean(s, 3, 1) == 1, "bind boolean");
    CHECK(msx_bind_null(s, 4) == 1, "bind null");
    CHECK(msx_bind_blob(s, 5, (const unsigned char *)"\x00\xff", 2) == 1, "bind blob");
    CHECK(msx_bind_number(s, 2, NAN) == 0 && has(msx_last_error(), "NaN"), "NaN is refused");
    CHECK(msx_bind_text(s, 0, "x") == 0, "parameter 0 is refused");
    CHECK(msx_stmt_param_count(s) == 5, "five parameters");
    int sr = msx_stmt_query(s);
    CHECK(sr != 0, "run the statement");
    EQ(msx_result_text(sr, 1, 0, 2), "O'Brien \xC3\xA9\t42.5\ttrue\tNULL\t0x00FF", "bound values come back");
    msx_result_free(sr);
    CHECK(msx_clear_bindings(s) == 1 && msx_stmt_param_count(s) == 0, "clear bindings");
    CHECK(msx_bind_text(s, 2, "x") == 1, "bind only the second");
    CHECK(msx_stmt_query(s) == 0 && has(msx_last_error(), "@p1 has no value"), "an unbound parameter is refused");
    msx_stmt_free(s);
    int s2 = msx_prepare(c, "insert into #t (id, name) values (@p1, @p2)");
    msx_bind_number(s2, 1, 3);
    msx_bind_text(s2, 2, "'; drop table #t; --");
    CHECK(msx_stmt_execute(s2) == 1, "a bound insert changes one row");
    EQ(msx_query_text(c, "select name from #t where id = 3", 0), "'; drop table #t; --", "an injection is only text");
    msx_stmt_free(s2);

    /* A long query, stepped. */
    int q = msx_query_start(c, "waitfor delay '00:00:01'; select 7 as seven");
    CHECK(q != 0, "query start");
    CHECK(msx_query(c, "select 1") == 0 && has(msx_last_error(), "running a query"), "the connection is busy meanwhile");
    int st = 0, steps = 0;
    while ((st = msx_query_step(q, 200)) == 0 && steps < 100) steps++;
    CHECK(st == 1 && steps >= 2, "steps until the server answers");
    int qr = msx_query_finish(q);
    CHECK(qr != 0, "finish");
    EQ(msx_result_value(qr, 1, 1), "7", "the stepped query's answer");
    msx_result_free(qr);
    int q2 = msx_query_start(c, "waitfor delay '00:00:05'; select 1");
    CHECK(q2 != 0, "a second long query");
    msx_query_cancel(q2);
    EQ(msx_query_text(c, "select 3", 0), "3", "after a cancel the connection is usable");
    CHECK(msx_query_step(q2, 0) == -1, "a cancelled run is stale");

    /* Big values come back whole. */
    EQ(msx_query_text(c, "select len(replicate(cast(N'x' as nvarchar(max)), 100000))", 0), "100000", "the server builds 100000 characters");
    const char *big = msx_query_text(c, "select replicate(cast(N'x' as nvarchar(max)), 100000)", 0);
    CHECK(msx_text_length(big) == 100000, "and they all arrive");

    /* Two connections, close all. The second takes the default, encrypt=require:
     * the login and everything after it go over TLS. */
    int c2 = msx_connect(server, user, pass, "", "");
    EQ(msx_query_text(c2, "select encrypt_option from sys.dm_exec_connections where session_id = @@spid", 0), "TRUE",
       "the default connection is encrypted");
    CHECK(c2 != 0 && msx_open_count() == 2, "a second connection");
    int r2 = msx_query(c2, "select 1");
    msx_close(c2);
    CHECK(msx_result_row_count(r2) == 0 && has(msx_last_error(), "is not an open result"), "closing a connection frees its results");
    CHECK(msx_close_all() == 1, "close all closes the first");
    CHECK(msx_is_open(c) == 0, "and its handle is stale");
}

int main(void)
{
    offline();
    const char *server = getenv("MSSQLXT_TEST_SERVER");
    const char *req = getenv("MSSQLXT_REQUIRE_SERVER");
    if (server && server[0]) {
        const char *user = getenv("MSSQLXT_TEST_USER");
        const char *pass = getenv("MSSQLXT_TEST_PASSWORD");
        live(server, user ? user : "sa", pass ? pass : "");
    } else if (req && strcmp(req, "1") == 0) {
        s_fail++;
        printf("FAIL MSSQLXT_REQUIRE_SERVER=1 but MSSQLXT_TEST_SERVER is not set\n");
    } else {
        printf("SKIP live checks: set MSSQLXT_TEST_SERVER to run them\n");
    }
    msx_shutdown();
    CHECK(msx_is_loaded() == 1, "FreeTDS loads again after shutdown");
    msx_shutdown();
    printf("mssqlxt smoke: %d passed, %d failed\n", s_pass, s_fail);
    return s_fail ? 1 : 0;
}
