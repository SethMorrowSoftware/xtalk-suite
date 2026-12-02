# Getting started with duckdbxt

duckdbxt runs SQL inside a stack, over files on disk and over tables of its own, with
DuckDB. This page is what to know before the [API reference](api-reference.md).

## The conventions

- **Handles are integers.** A database, a result, a prepared statement and a running query
  are numbers; 0 is "none". A handle to something closed is refused by every call,
  harmlessly: getters answer 0 or empty, actions do nothing. Closing a database frees every
  result, statement and running query of it.
- **Rows, columns and parameters are numbered from 1.**
- **Every parameter is typed.** A number parameter must be given a number: empty is an
  engine error at the call, before duckdbxt sees it. Where a call takes flags and you want
  none, pass 0.
- **Nothing throws.** A refused call returns 0, -1, false or empty, and `duckLastError()`
  says why, in DuckDB's own words for an SQL error. The one exception is a native library
  from a different release than the binding: the first call throws and names the ABI it
  needs.
- **Text is Unicode** both ways.

## Opening a database

```livecodescript
put duckOpen(empty, empty) into sDB                                         -- in memory
put duckOpen(specialFolderPath("documents") & "/shop.duckdb", empty) into sDB -- a file
```

An in-memory database is gone when it is closed, and it is all you need to query files. A
database file is created if it is not there. Settings go in the second parameter, one
`name=value` a line:

```livecodescript
put "access_mode=READ_ONLY" & return & "threads=2" & return & "memory_limit=1GB" into tSettings
put duckOpen(tPath, tSettings) into sDB
```

One program at a time may open a database file for writing; two programs may share one only
if both open it read-only. Close a database with `duckClose`, and call `duckCloseAll()` when
the stack closes: DuckDB holds memory and a lock on the file until then.

**On Android** set `temp_directory` to a folder of the app's own, the engine's cache folder,
for example: DuckDB writes there only when a query does not fit in memory.

## Querying files

A file name in quotes is a table:

```livecodescript
put duckQueryText(sDB, "SELECT * FROM 'people.csv' WHERE age > 40 ORDER BY name", 1) into field "people"
```

DuckDB reads CSV, Parquet and JSON files where they are, without loading them first. It
looks at the start of a CSV file to guess its separator, its heading line and each column's
type; when it guesses wrong, say so with `read_csv`:

```sql
SELECT * FROM read_csv('export.txt', delim = ';', header = true, dateformat = '%d/%m/%Y')
SELECT * FROM read_parquet('sales/*.parquet')            -- every file in a folder, as one
SELECT * FROM read_json('orders.json')
```

A path that comes from the user goes into SQL through `duckQuoteText`, which doubles any
single quote in it:

```livecodescript
put "SELECT count(*) FROM" && duckQuoteText(tPath) into tSQL
```

Writing a result out is `COPY`:

```livecodescript
get duckExecute(sDB, "COPY (SELECT * FROM 'big.csv') TO 'big.parquet' (FORMAT parquet)")
```

A Parquet copy of a large CSV file is usually a fraction of its size and many times faster to
query again.

## Three ways to read a result

**As one text**, for a field or a file. `duckQueryText` runs the query and returns one line a
row, tabs between fields. Flag 1 adds a line of column names first; flag 2 writes NULL as
`NULL` (otherwise an empty field). A tab, return or line feed inside a value becomes a space,
so the text always splits into the rows and columns it shows.

**Value by value.** `duckQuery` keeps the result until `duckResultFree`:

```livecodescript
put duckQuery(sDB, "SELECT name, price, tags FROM 'products.parquet'") into tR
repeat with tRow = 1 to duckResultRowCount(tR)
   if duckResultIsNull(tR, tRow, 2) then next repeat
   add duckResultNumber(tR, tRow, 2) to tTotal
end repeat
put duckResultColumnName(tR, 3) && duckResultColumnType(tR, 3) -- "tags VARCHAR[]"
duckResultFree tR
```

`duckResultValue` is any value as DuckDB writes it: a date as `2026-11-30`, a list as
`[a, b]`, a struct as `{'x': 1}`. `duckResultNumber` converts a value to a number (0 for one
that is not), and `duckResultIsNull` tells an empty text from a NULL.

**A part at a time.** `duckResultText(tR, tFirst, tCount, tFlags)` is the text of some rows of
a kept result (a count of 0 is every row to the end): a page of a large result, or the way
past the 256 MB that one text may hold.

## Values a user typed: prepared statements

Never join a user's text into SQL. Prepare the statement once with `?` or `$1` where the
values go, bind them, and run it as often as you like:

```livecodescript
put duckPrepare(sDB, "INSERT INTO notes (id, body, done) VALUES (?, ?, ?)") into tStmt
repeat with i = 1 to the number of lines of field "notes"
   get duckBindNumber(tStmt, 1, i)
   get duckBindText(tStmt, 2, line i of field "notes")
   get duckBindBoolean(tStmt, 3, false)
   get duckStmtExecute(tStmt)
end repeat
duckStmtFree tStmt
```

Each bind returns false when it is refused (a parameter number out of range, say).
`duckBindNull` binds NULL, `duckBindBlob` binds binary data, `duckClearBindings` clears them
all, and `duckStmtParamIndex` finds a named parameter (`$name`). `duckStmtQuery` runs a
statement that returns rows and gives a result handle. For the rare place a parameter cannot
go (a table's name), `duckQuoteName` quotes a name the way `duckQuoteText` quotes a value.

## A long query, a step at a time

A query over a large file can take seconds or minutes, and while `duckQueryText` runs the
stack does not redraw. Run it from a timer instead:

```livecodescript
on startReport
   put duckQueryStart(sDB, "SELECT region, sum(amount) FROM 'huge.csv' GROUP BY 1") into sRun
   if sRun is 0 then answer duckLastError()
   else send "stepReport" to me in 20 milliseconds
end startReport

on stepReport
   local tState, tResult
   put duckQueryStep(sRun, 50) into tState
   if tState is 0 then
      set the thumbPosition of scrollbar "progress" to max(0, duckProgress(sDB))
      send "stepReport" to me in 20 milliseconds
   else if tState is 1 then
      put duckQueryFinish(sRun) into tResult
      put duckResultText(tResult, 1, 0, 1) into field "report"
      duckResultFree tResult
   else
      answer duckLastError()
      duckQueryCancel sRun
   end if
end stepReport
```

`duckQueryStart` takes ONE statement. `duckQueryStep` works for about the milliseconds given
(DuckDB's own threads keep working between calls) and answers 0 while the query runs, 1 when
it is ready and -1 when it failed. `duckProgress` is a percentage, or -1 when DuckDB cannot
tell. A Stop button calls `duckQueryCancel`; `duckInterrupt` stops whatever the database is
running.

A database runs ONE query at a time. Until `duckQueryFinish` or `duckQueryCancel` takes the
stepped query, any other call that runs SQL on the same database is refused (`duckLastError`
names the way out) rather than silently ending the query; reading a result you already hold,
`duckProgress` and `duckInterrupt` still work. Disable the buttons that query while a report
runs, or open the file a second time with `duckOpen` for queries alongside it.

## Rows in from a table, and from Excel

`duckInsertText` adds a tab-delimited table to a table that exists, every row or none:

```livecodescript
get duckExecute(sDB, "CREATE TABLE sales (region VARCHAR, month DATE, amount DOUBLE)")
put duckInsertText(sDB, "sales", field "sales", 1) into tAdded    -- 1: skip a heading line
if tAdded < 0 then answer duckLastError()                         -- names the line refused
```

Inside a transaction of your own (`duckExecute(sDB, "BEGIN TRANSACTION")`), the rows go in
with the rest of your work and your `COMMIT` keeps them. A -1 there means some rows before
the refused line may already be in your transaction: roll it back with `ROLLBACK`.

Each field is converted to its column's type; an empty field is NULL unless flag 2 keeps it as
empty text. With xlsxt, an Excel sheet becomes SQL rows in two calls:

```livecodescript
put xlReadOpen(tWorkbook) into tReader
get duckInsertText(sDB, "sales", xlReadGrid(tReader, 1, 1, 1, 0, 0), 1)
xlReadClose tReader
```

## The limits

| What | Limit |
|---|---|
| One text result (`duckQueryText`, `duckResultText`) | 256 MB; page with `duckResultText` |
| Open handles of all kinds | 65,535 |
| Settings given to `duckOpen` | 64 lines |
| Statements in `duckQueryStart` or `duckPrepare` | one |

A kept result is held in memory until it is freed; a query over a file larger than memory is
fine, but its RESULT must fit.

## What this build does not do

- **No extensions.** `INSTALL` and `LOAD` are refused: nothing is downloaded and nothing is
  loaded from disk. Parquet and JSON are built in. So there is no reading over HTTP or from
  S3 (DuckDB's httpfs), no spatial functions, and no reading `.xlsx` (use xlsxt as above).
- **No web version yet.**
- **SQL is as powerful as a script.** It can read and write any file the stack can
  (`COPY ... TO`, `read_csv('/any/path')`). Treat SQL you did not write as you would a script
  you did not write.
