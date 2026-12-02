# duckdbxt API reference

The 42 public handlers, from the doc blocks in `src/duckdbxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has what is built in, how rows and
columns are counted, the limits every call is held to, and what a failed call looks like.

## The library

### `duckABIVersion`

`duckABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 1.

### `duckLibraryVersion`

`duckLibraryVersion() returns String`

Returns the version of DuckDB inside the library.

Returns: DuckDB's version, such as "v1.5.6".

It throws if the library on disk has a different ABI from this binding, which means the two come from different releases.

```
put duckLibraryVersion() into field "status"
```

### `duckLastError`

`duckLastError() returns String`

Returns why the last refused call was refused.

Returns: DuckDB's message (a syntax error, a missing table, a value that does not fit its column), or empty if the last call that could fail did not.

A call that cannot do what it was asked returns 0, -1, false or empty; it never throws. This says what was wrong.

## Databases

### `duckOpen`

`duckOpen(in pPath as String, in pOptions as String) returns Integer`

Opens a database file, creating it if need be, or a new one in memory.

- pPath: The database file (".duckdb" by convention), or empty for a database that lives in memory and is gone when it is closed.
- pOptions: Settings, one "name=value" a line, or empty. Any of the settings DuckDB has, such as "access_mode=READ_ONLY", "threads=2", "memory_limit=1GB" or "temp_directory=" and a folder (where a query too big for memory spills).

Returns: A database handle, or 0 if it could not be opened (`duckLastError` says why).

You do not need a database file to query files: an in-memory database (empty path) reads CSV, Parquet and JSON files straight from SQL, as in the example. A file opened by one program at a time; two programs may share one file only if both open it with "access_mode=READ_ONLY". On Android give temp_directory a folder of the app's own (the engine's cache folder): DuckDB writes there only when a query does not fit in memory. Close it with `duckClose`.

```
put duckOpen(specialFolderPath("documents") & "/sales.duckdb", empty) into sDB
put duckQueryText(sDB, "SELECT region, sum(amount) FROM 'orders.csv' GROUP BY 1", 1) into field "report"
```

### `duckClose`

`duckClose(in pDatabase as Integer) returns nothing`

Closes a database and everything that came from it.

- pDatabase: A database handle from `duckOpen`.

Its results, prepared statements and running queries are closed too, and every one of their handles is dead afterwards. Closing a handle that is not open does nothing. Call `duckCloseAll` when your stack closes.

### `duckCloseAll`

`duckCloseAll() returns Integer`

Closes every open database.

Returns: How many databases were open.

```
on closeStack
get duckCloseAll()
end closeStack
```

### `duckOpenCount`

`duckOpenCount() returns Integer`

Returns how many databases are open.

Returns: The number of open database handles.

### `duckIsOpen`

`duckIsOpen(in pDatabase as Integer) returns Boolean`

Says whether a database handle is open.

- pDatabase: A database handle.

Returns: True if it is open.

### `duckInterrupt`

`duckInterrupt(in pDatabase as Integer) returns nothing`

Asks the query running on a database to stop.

- pDatabase: A database handle from `duckOpen`.

Use it with a query started by `duckQueryStart`: the query stops at its next check and `duckQueryStep` then answers -1.

### `duckProgress`

`duckProgress(in pDatabase as Integer) returns Number`

Returns how far the running query of a database has got.

- pDatabase: A database handle from `duckOpen`.

Returns: A number from 0 to 100, or -1 when DuckDB cannot tell (no query is running, or it is one DuckDB does not measure).

Ask it between calls of `duckQueryStep` to show a progress bar.

## Running SQL

### `duckExecute`

`duckExecute(in pDatabase as Integer, in pSQL as String) returns Number`

Runs SQL that returns no rows you need.

- pDatabase: A database handle from `duckOpen`.
- pSQL: One statement, or several separated by semicolons.

Returns: How many rows the last statement changed, or -1 if a statement failed (`duckLastError` says why).

For CREATE, INSERT, UPDATE, DELETE, COPY and the like. Never build SQL from text a user typed: put a value in with a prepared statement (`duckPrepare`), or quote it with `duckQuoteText`.

```
get duckExecute(sDB, "CREATE TABLE notes (id INTEGER, body VARCHAR)")
get duckExecute(sDB, "COPY (SELECT * FROM 'big.csv') TO 'big.parquet' (FORMAT parquet)")
```

### `duckQuery`

`duckQuery(in pDatabase as Integer, in pSQL as String) returns Integer`

Runs a query and keeps its result.

- pDatabase: A database handle from `duckOpen`.
- pSQL: The query (several statements may be given; the result is the last one's).

Returns: A result handle, or 0 if the query failed (`duckLastError` says why).

The whole result is held in memory until `duckResultFree`. For a table you only want to show, `duckQueryText` is one call.

```
put duckQuery(sDB, "SELECT name, price FROM 'products.parquet' ORDER BY price DESC LIMIT 10") into tR
repeat with i = 1 to duckResultRowCount(tR)
put duckResultValue(tR, i, 1) & tab & duckResultNumber(tR, i, 2) & return after tList
end repeat
duckResultFree tR
```

### `duckQueryText`

`duckQueryText(in pDatabase as Integer, in pSQL as String, in pFlags as Integer) returns String`

Runs a query and returns its result as a tab-delimited table.

- pDatabase: A database handle from `duckOpen`.
- pSQL: The query.
- pFlags: 0, or the sum of: 1 for a first line of column names; 2 to write NULL as "NULL" (otherwise an empty field).

Returns: One line a row, fields separated by tabs, with no return after the last line; empty if the query failed (`duckLastError` says why) or found no rows.

A tab, return or line feed inside a value becomes a space, so the text always splits into the rows and columns it shows; read a value exactly with `duckResultValue`. A result over 256 MB is refused: read it a part at a time with `duckQuery` and `duckResultText`.

```
put duckQueryText(sDB, "SELECT * FROM read_csv('people.csv') WHERE age > 40", 1) into field "people"
```

### `duckQuoteText`

`duckQuoteText(in pText as String) returns String`

Returns a text as an SQL string literal.

- pText: Any text, such as a file name.

Returns: pText in single quotes, each single quote in it doubled.

For a file name or a value written into SQL by hand. A value from a user is safer bound to a prepared statement (`duckPrepare`).

```
put "SELECT count(*) FROM read_csv(" & duckQuoteText(tPath) & ")" into tSQL
```

### `duckQuoteName`

`duckQuoteName(in pText as String) returns String`

Returns a text as an SQL name.

- pText: A table or column name.

Returns: pText in double quotes, each double quote in it doubled.

```
get duckExecute(sDB, "DROP TABLE IF EXISTS " & duckQuoteName(tTable))
```

## Results

### `duckResultRowCount`

`duckResultRowCount(in pResult as Integer) returns Number`

Returns how many rows a result has.

- pResult: A result handle from `duckQuery`, `duckStmtQuery` or `duckQueryFinish`.

Returns: The number of rows; 0 for a closed handle.

### `duckResultColumnCount`

`duckResultColumnCount(in pResult as Integer) returns Integer`

Returns how many columns a result has.

- pResult: A result handle.

Returns: The number of columns; 0 for a closed handle.

### `duckResultRowsChanged`

`duckResultRowsChanged(in pResult as Integer) returns Number`

Returns how many rows the statement behind a result changed.

- pResult: A result handle.

Returns: The count for an INSERT, UPDATE or DELETE; 0 for a query.

### `duckResultColumnName`

`duckResultColumnName(in pResult as Integer, in pColumn as Integer) returns String`

Returns the name of a column of a result.

- pResult: A result handle.
- pColumn: The column, from 1.

Returns: Its name, or empty if there is no such column.

### `duckResultColumnType`

`duckResultColumnType(in pResult as Integer, in pColumn as Integer) returns String`

Returns the type of a column of a result.

- pResult: A result handle.
- pColumn: The column, from 1.

Returns: DuckDB's name for it: INTEGER, BIGINT, DOUBLE, DECIMAL(18,2), VARCHAR, DATE, TIMESTAMP, BOOLEAN, BLOB, LIST, STRUCT, and so on; empty if there is no such column.

### `duckResultValue`

`duckResultValue(in pResult as Integer, in pRow as Integer, in pColumn as Integer) returns String`

Returns one value of a result as text, exactly.

- pResult: A result handle.
- pRow: The row, from 1.
- pColumn: The column, from 1.

Returns: The value as DuckDB writes it (a date as 2024-03-01, true or false, a list as [1, 2]); empty for NULL, and for a row or column that is not there.

Tabs and line breaks inside the value are kept. Tell an empty text from NULL with `duckResultIsNull`.

### `duckResultIsNull`

`duckResultIsNull(in pResult as Integer, in pRow as Integer, in pColumn as Integer) returns Boolean`

Says whether one value of a result is NULL.

- pResult: A result handle.
- pRow: The row, from 1.
- pColumn: The column, from 1.

Returns: True if it is NULL.

### `duckResultNumber`

`duckResultNumber(in pResult as Integer, in pRow as Integer, in pColumn as Integer) returns Number`

Returns one value of a result as a number.

- pResult: A result handle.
- pRow: The row, from 1.
- pColumn: The column, from 1.

Returns: The value as a number; 0 for NULL or for a value that is not a number.

Script numbers are doubles: a BIGINT past 2^53 loses its last digits here; read it with `duckResultValue` to keep them.

### `duckResultText`

`duckResultText(in pResult as Integer, in pFirst as Integer, in pCount as Integer, in pFlags as Integer) returns String`

Returns some rows of a result as a tab-delimited table.

- pResult: A result handle.
- pFirst: The first row, from 1.
- pCount: How many rows; 0 for all of them to the end.
- pFlags: As for `duckQueryText`: 1 for a line of column names first, 2 for NULL as "NULL".

Returns: One line a row, fields separated by tabs.

```
put duckResultText(tR, 1, 100, 1) into field "page"   -- the first hundred
```

### `duckResultFree`

`duckResultFree(in pResult as Integer) returns nothing`

Frees a result.

- pResult: A result handle.

The handle is dead afterwards; freeing it again does nothing.

## Prepared statements

### `duckPrepare`

`duckPrepare(in pDatabase as Integer, in pSQL as String) returns Integer`

Prepares SQL with parameters, to run with values bound to them.

- pDatabase: A database handle from `duckOpen`.
- pSQL: One statement, with ? (or $1, $2, or $name) where each value goes.

Returns: A statement handle, or 0 if it could not be prepared (`duckLastError` says why).

A value bound to a parameter is never read as SQL, so this is the safe way to use text a user typed.

```
put duckPrepare(sDB, "INSERT INTO notes VALUES (?, ?)") into tS
repeat with i = 1 to the number of lines of tNotes
get duckBindNumber(tS, 1, i)
get duckBindText(tS, 2, line i of tNotes)
get duckStmtExecute(tS)
end repeat
duckStmtFree tS
```

### `duckStmtParamCount`

`duckStmtParamCount(in pStatement as Integer) returns Integer`

Returns how many parameters a prepared statement has.

- pStatement: A statement handle from `duckPrepare`.

Returns: The number of parameters.

### `duckStmtParamIndex`

`duckStmtParamIndex(in pStatement as Integer, in pName as String) returns Integer`

Returns the number of a named parameter.

- pStatement: A statement handle from `duckPrepare`.
- pName: The name, as written after $ in the SQL (without the $).

Returns: Its number, for the bind calls; 0 if there is none of that name.

### `duckBindText`

`duckBindText(in pStatement as Integer, in pIndex as Integer, in pText as String) returns Boolean`

Binds a text to a parameter of a prepared statement.

- pStatement: A statement handle from `duckPrepare`.
- pIndex: The parameter, from 1.
- pText: The value. DuckDB converts it to the parameter's type, so a date or a number may be given as text.

Returns: True if it was bound; false if not (`duckLastError` says why).

### `duckBindNumber`

`duckBindNumber(in pStatement as Integer, in pIndex as Integer, in pValue as Number) returns Boolean`

Binds a number to a parameter of a prepared statement.

- pStatement: A statement handle from `duckPrepare`.
- pIndex: The parameter, from 1.
- pValue: The value.

Returns: True if it was bound.

### `duckBindBoolean`

`duckBindBoolean(in pStatement as Integer, in pIndex as Integer, in pValue as Boolean) returns Boolean`

Binds true or false to a parameter of a prepared statement.

- pStatement: A statement handle from `duckPrepare`.
- pIndex: The parameter, from 1.
- pValue: The value.

Returns: True if it was bound.

### `duckBindNull`

`duckBindNull(in pStatement as Integer, in pIndex as Integer) returns Boolean`

Binds NULL to a parameter of a prepared statement.

- pStatement: A statement handle from `duckPrepare`.
- pIndex: The parameter, from 1.

Returns: True if it was bound.

### `duckBindBlob`

`duckBindBlob(in pStatement as Integer, in pIndex as Integer, in pData as Data) returns Boolean`

Binds bytes to a parameter of a prepared statement.

- pStatement: A statement handle from `duckPrepare`.
- pIndex: The parameter, from 1.
- pData: The bytes (a BLOB value). Empty data is refused: bind NULL, or an empty text, instead.

Returns: True if it was bound.

### `duckClearBindings`

`duckClearBindings(in pStatement as Integer) returns Boolean`

Unbinds every parameter of a prepared statement.

- pStatement: A statement handle from `duckPrepare`.

Returns: True if it worked.

### `duckStmtQuery`

`duckStmtQuery(in pStatement as Integer) returns Integer`

Runs a prepared statement and keeps its result.

- pStatement: A statement handle from `duckPrepare`, its parameters bound.

Returns: A result handle, or 0 if it failed.

### `duckStmtExecute`

`duckStmtExecute(in pStatement as Integer) returns Number`

Runs a prepared statement that returns no rows you need.

- pStatement: A statement handle from `duckPrepare`, its parameters bound.

Returns: How many rows it changed, or -1 if it failed.

The values stay bound, so a loop may change only some of them before running it again.

### `duckStmtFree`

`duckStmtFree(in pStatement as Integer) returns nothing`

Frees a prepared statement.

- pStatement: A statement handle.

## A long query, a step at a time

### `duckQueryStart`

`duckQueryStart(in pDatabase as Integer, in pSQL as String) returns Integer`

Starts a query that runs a step at a time, so a long one does not freeze your stack.

- pDatabase: A database handle from `duckOpen`.
- pSQL: ONE statement.

Returns: A running-query handle, or 0 if it could not be started.

Call `duckQueryStep` from a timer until it answers 1, then take the result with `duckQueryFinish`. DuckDB's own threads keep working between your calls.

```
on startReport
put duckQueryStart(sDB, "SELECT * FROM 'huge.csv' WHERE amount > 1000") into sRun
send "stepReport" to me in 20 milliseconds
end startReport
```

### `duckQueryStep`

`duckQueryStep(in pQuery as Integer, in pMilliseconds as Integer) returns Integer`

Works on a running query for a moment.

- pQuery: A running-query handle from `duckQueryStart`.
- pMilliseconds: About how long to work before returning (at most 1000).

Returns: 0 while it is still running, 1 when it is ready for `duckQueryFinish`, -1 if it failed (`duckLastError` says why).

### `duckQueryFinish`

`duckQueryFinish(in pQuery as Integer) returns Integer`

Returns the result of a running query that is ready.

- pQuery: A running-query handle that `duckQueryStep` answered 1 for.

Returns: A result handle, or 0 if the query failed.

The running-query handle is dead afterwards. Called before the query is ready, it waits for it.

### `duckQueryCancel`

`duckQueryCancel(in pQuery as Integer) returns nothing`

Stops a running query and frees it.

- pQuery: A running-query handle.

Harmless on one that has finished or been freed.

## Rows in

### `duckInsertText`

`duckInsertText(in pDatabase as Integer, in pTable as String, in pText as String, in pFlags as Integer) returns Number`

Adds the rows of a tab-delimited table to a table of a database.

- pDatabase: A database handle from `duckOpen`.
- pTable: The table, which must exist (a name, or schema.name).
- pText: One line a row, fields separated by tabs, as many fields as the table has columns.
- pFlags: 0, or the sum of: 1 when the first line is a header to skip; 2 to keep an empty field as empty text (otherwise it is NULL).

Returns: How many rows were added, or -1 if a row was refused (`duckLastError` names its line).

DuckDB converts each field to its column's type. All the rows go in or none do: they are added in one transaction of their own. When you have a transaction open yourself (BEGIN TRANSACTION), they go in inside yours, and a -1 means some rows before the refused one may be in it: roll it back with duckExecute(pDatabase, "ROLLBACK").

```
-- an Excel sheet into SQL, with xlsxt:
get duckExecute(sDB, "CREATE TABLE sales (region VARCHAR, month DATE, amount DOUBLE)")
get duckInsertText(sDB, "sales", xlReadGrid(tReader, 1, 1, 1, 0, 0), 1)
```
