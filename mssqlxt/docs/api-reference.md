# mssqlxt API reference

The 43 public handlers, from the doc blocks in `src/mssqlxt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has what is built in, how rows and
columns are counted, the limits every call is held to, and what a failed call looks like.

## The library

### `mssqlABIVersion`

`mssqlABIVersion() returns Integer`

Returns the ABI number of the native library that is loaded.

Returns: The ABI number; this binding needs 1.

### `mssqlLibraryVersion`

`mssqlLibraryVersion() returns String`

Returns the versions of mssqlxt and of the FreeTDS library beside it.

Returns: Text such as "mssqlxt ABI 1; freetds v1.5.9", or one that says FreeTDS could not be loaded.

It throws if the library on disk has a different ABI from this binding, which means the two come from different releases.

```
put mssqlLibraryVersion() into field "status"
```

### `mssqlLastError`

`mssqlLastError() returns String`

Returns why the last refused call was refused.

Returns: The server's message (a syntax error, a missing table, a failed login) or mssqlxt's own, or empty if the last call that could fail did not.

A call that cannot do what it was asked returns 0, -1, false or empty; it never throws. This says what was wrong, in the server's words when the server said something.

### `mssqlMessages`

`mssqlMessages() returns String`

Returns the informational messages the server has sent since you last asked.

Returns: One message a line (the text of PRINT statements, and notices such as "Warning: Null value is eliminated by an aggregate"), or empty.

Messages are kept until this is called, up to 1 MB, from every connection. Errors do not appear here: a refused call's message is `mssqlLastError`.

```
get mssqlExecute(sConn, "EXEC dbo.nightly_cleanup")
put mssqlMessages() after field "log"
```

### `mssqlIsLoaded`

`mssqlIsLoaded() returns Boolean`

Says whether the FreeTDS library could be loaded.

Returns: True if freetds.dll, freetds.so or freetds.dylib was found beside the mssqlxt library and loaded.

mssqlxt keeps FreeTDS, the part that speaks to SQL Server, in a library of its own beside it. If this answers false, `mssqlLastError` names the folder it looked in: copy the FreeTDS library from the same release there.

## Connections

### `mssqlConnect`

`mssqlConnect(in pServer as String, in pUser as String, in pPassword as String, in pDatabase as String, in pOptions as String) returns Integer`

Connects to a SQL Server or Azure SQL database.

- pServer: The server's host name or address, with ",port" after it when it is not 1433, such as "db.example.com" or "10.0.0.5,14330".
- pUser: A SQL Server login name.
- pPassword: Its password.
- pDatabase: The database to use, or empty for the login's default.
- pOptions: Settings, one "name=value" a line, or empty. encrypt is off, request, require (the default) or strict; port is a port number; login_timeout and query_timeout are seconds (15 and 0, which waits for ever). query_timeout is this connection's own: a call that waits longer for the server is cancelled and fails, saying so, and the connection and its open transaction stay usable; app is the name the server shows for the connection; read_only=true asks for a read-only connection; language is a SQL Server language name.

Returns: A connection handle, or 0 if it could not connect (`mssqlLastError` says why).

The connection is encrypted unless you ask otherwise: with encrypt=require the login and everything after it go over TLS, and a server that cannot encrypt is refused. The server's certificate is not checked (as with TrustServerCertificate in Microsoft's drivers). encrypt=strict is TDS 8: TLS before anything else, and the certificate checked against OpenSSL's default trust store, which a Linux system has; a self-signed certificate is refused. Windows logins (integrated security) are not supported; use a SQL Server login. Every value comes back as UTF-8 text. Close the connection with `mssqlClose`.

```
put mssqlConnect("sql.example.com", "reports", tPassword, "Sales", "login_timeout=10") into sConn
if sConn is 0 then answer mssqlLastError()
```

### `mssqlClose`

`mssqlClose(in pConnection as Integer) returns nothing`

Closes a connection and everything that came from it.

- pConnection: A connection handle from `mssqlConnect`.

Its results, prepared statements and running queries are closed too, and every one of their handles is dead afterwards. Closing a handle that is not open does nothing. Call `mssqlCloseAll` when your stack closes.

### `mssqlCloseAll`

`mssqlCloseAll() returns Integer`

Closes every open connection.

Returns: How many connections were open.

```
on closeStack
get mssqlCloseAll()
end closeStack
```

### `mssqlOpenCount`

`mssqlOpenCount() returns Integer`

Returns how many connections are open.

Returns: The number of open connection handles.

### `mssqlIsOpen`

`mssqlIsOpen(in pConnection as Integer) returns Boolean`

Says whether a connection is open and still reaches its server.

- pConnection: A connection handle.

Returns: True if it is open and the link to the server has not been lost.

A connection whose server went away answers false; close it and connect again.

## Running SQL

### `mssqlExecute`

`mssqlExecute(in pConnection as Integer, in pSQL as String) returns Number`

Runs SQL that returns no rows you need.

- pConnection: A connection handle from `mssqlConnect`.
- pSQL: A batch: one statement or several.

Returns: How many rows the batch changed, or -1 if it failed (`mssqlLastError` says why).

For INSERT, UPDATE, DELETE, CREATE, EXEC and the like. Never build SQL from text a user typed: put a value in with a prepared statement (`mssqlPrepare`), or quote it with `mssqlQuoteText`. GO is not SQL (it is a word SQL Server's tools split scripts at): run each part on its own.

```
get mssqlExecute(sConn, "UPDATE orders SET shipped = 1 WHERE id = 42")
```

### `mssqlQuery`

`mssqlQuery(in pConnection as Integer, in pSQL as String) returns Integer`

Runs a query and keeps its results.

- pConnection: A connection handle from `mssqlConnect`.
- pSQL: A batch; each SELECT in it gives a result set.

Returns: A result handle, or 0 if the batch failed (`mssqlLastError` says why).

Every row is read before this returns and held in memory until `mssqlResultFree`. A batch with several SELECTs gives several result sets. The first is selected, and `mssqlResultSelect` moves to another. For a table you only want to show, `mssqlQueryText` is one call.

```
put mssqlQuery(sConn, "SELECT TOP 10 name, price FROM products ORDER BY price DESC") into tR
repeat with i = 1 to mssqlResultRowCount(tR)
put mssqlResultValue(tR, i, 1) & tab & mssqlResultNumber(tR, i, 2) & return after tList
end repeat
mssqlResultFree tR
```

### `mssqlQueryText`

`mssqlQueryText(in pConnection as Integer, in pSQL as String, in pFlags as Integer) returns String`

Runs a query and returns its result as a tab-delimited table.

- pConnection: A connection handle from `mssqlConnect`.
- pSQL: The query.
- pFlags: 0, or the sum of: 1 for a first line of column names; 2 to write NULL as "NULL" (otherwise an empty field).

Returns: One line a row, fields separated by tabs, with no return after the last line; empty if the query failed (`mssqlLastError` says why) or found no rows.

The last result set of the batch is the one returned. A tab, return or line feed inside a value becomes a space, so the text always splits into the rows and columns it shows; read a value exactly with `mssqlResultValue`. A result over 256 MB is refused.

```
put mssqlQueryText(sConn, "SELECT id, name, city FROM customers WHERE country = 'NZ'", 1) into field "customers"
```

### `mssqlQuoteText`

`mssqlQuoteText(in pText as String) returns String`

Returns a text as a SQL Server Unicode string literal.

- pText: Any text.

Returns: pText in single quotes after an N, each single quote in it doubled.

For a value written into SQL by hand. A value from a user is safer bound to a prepared statement (`mssqlPrepare`).

```
put "SELECT * FROM files WHERE path = " & mssqlQuoteText(tPath) into tSQL
```

### `mssqlQuoteName`

`mssqlQuoteName(in pText as String) returns String`

Returns a text as a SQL Server name.

- pText: A table or column name.

Returns: pText in square brackets, each ] in it doubled.

```
get mssqlExecute(sConn, "DROP TABLE IF EXISTS " & mssqlQuoteName(tTable))
```

## Results

### `mssqlResultSetCount`

`mssqlResultSetCount(in pResult as Integer) returns Integer`

Returns how many result sets a result holds.

- pResult: A result handle from `mssqlQuery`, `mssqlStmtQuery` or `mssqlQueryFinish`.

Returns: The number of result sets (one for each SELECT that returned columns); 0 for a closed handle.

### `mssqlResultSelect`

`mssqlResultSelect(in pResult as Integer, in pSet as Integer) returns Boolean`

Chooses which result set of a result the other result calls read.

- pResult: A result handle.
- pSet: A result set number, from 1.

Returns: True if there is such a set.

```
put mssqlQuery(sConn, "SELECT * FROM orders; SELECT count(*) FROM orders") into tR
get mssqlResultSelect(tR, 2)
put mssqlResultValue(tR, 1, 1) into tCount
```

### `mssqlResultRowCount`

`mssqlResultRowCount(in pResult as Integer) returns Number`

Returns how many rows the selected result set has.

- pResult: A result handle.

Returns: The number of rows; 0 for a closed handle.

### `mssqlResultColumnCount`

`mssqlResultColumnCount(in pResult as Integer) returns Integer`

Returns how many columns the selected result set has.

- pResult: A result handle.

Returns: The number of columns; 0 for a closed handle.

### `mssqlResultRowsChanged`

`mssqlResultRowsChanged(in pResult as Integer) returns Number`

Returns how many rows the batch of a result changed.

- pResult: A result handle.

Returns: The rows its INSERT, UPDATE and DELETE statements changed, added together; 0 when none did.

### `mssqlResultColumnName`

`mssqlResultColumnName(in pResult as Integer, in pColumn as Integer) returns String`

Returns a column's name.

- pResult: A result handle.
- pColumn: A column number, from 1.

Returns: The name, or empty for a column with none (such as count(*) with no AS) or a column that does not exist.

### `mssqlResultColumnType`

`mssqlResultColumnType(in pResult as Integer, in pColumn as Integer) returns String`

Returns a column's SQL Server type.

- pResult: A result handle.
- pColumn: A column number, from 1.

Returns: The type as the server declares it, in lower case, such as "int", "nvarchar(50)", "decimal(10,2)" or "datetime2".

### `mssqlResultValue`

`mssqlResultValue(in pResult as Integer, in pRow as Integer, in pColumn as Integer) returns String`

Returns one value of the selected result set as text.

- pResult: A result handle.
- pRow: A row number, from 1.
- pColumn: A column number, from 1.

Returns: The value as text, or empty for NULL (`mssqlResultIsNull` tells the two apart) or a row or column that does not exist.

Numbers are written with a period, whatever the system's locale; a bit is true or false; a date and time is ISO text such as "2026-11-30 12:34:56.789"; binary data is 0x and hex digits; a uniqueidentifier is its usual 36 characters.

### `mssqlResultIsNull`

`mssqlResultIsNull(in pResult as Integer, in pRow as Integer, in pColumn as Integer) returns Boolean`

Says whether a value is NULL.

- pResult: A result handle.
- pRow: A row number, from 1.
- pColumn: A column number, from 1.

Returns: True if the value is NULL.

### `mssqlResultNumber`

`mssqlResultNumber(in pResult as Integer, in pRow as Integer, in pColumn as Integer) returns Number`

Returns one value of the selected result set as a number.

- pResult: A result handle.
- pRow: A row number, from 1.
- pColumn: A column number, from 1.

Returns: The value as a number; 1 for a true bit; 0 for NULL, for text that is not a number, and for a row or column that does not exist.

A number crosses as a double, so a bigint over 2^53 or a decimal with more than 15 significant digits loses its last digits: read those with `mssqlResultValue`.

### `mssqlResultText`

`mssqlResultText(in pResult as Integer, in pFirst as Integer, in pCount as Integer, in pFlags as Integer) returns String`

Returns rows of the selected result set as a tab-delimited table.

- pResult: A result handle.
- pFirst: The first row, from 1.
- pCount: How many rows, or 0 for all the rest.
- pFlags: 0, or the sum of: 1 for a first line of column names; 2 to write NULL as "NULL".

Returns: One line a row, fields separated by tabs, with no return after the last line.

As `mssqlQueryText` writes it: a tab, return or line feed in a value becomes a space.

### `mssqlResultFree`

`mssqlResultFree(in pResult as Integer) returns nothing`

Frees a result.

- pResult: A result handle.

Its handle is dead afterwards. Freeing a handle that is not open does nothing.

## Prepared statements

### `mssqlPrepare`

`mssqlPrepare(in pConnection as Integer, in pSQL as String) returns Integer`

Prepares SQL with parameters, so values go in without being joined into the text.

- pConnection: A connection handle from `mssqlConnect`.
- pSQL: SQL that names its parameters @p1, @p2 and so on.

Returns: A statement handle, or 0 if it could not be prepared.

Bind every parameter with mssqlBindText, `mssqlBindNumber`, `mssqlBindBoolean`, `mssqlBindNull` or `mssqlBindBlob`, then run it with `mssqlStmtQuery` or `mssqlStmtExecute`; bind again and run again as often as you like. It runs through SQL Server's sp_executesql, so a bound value is never read as SQL and the server reuses one plan. A text binds as nvarchar(max), a number as float, a boolean as bit, binary data as varbinary(max).

```
put mssqlPrepare(sConn, "SELECT * FROM customers WHERE name = @p1 AND age > @p2") into tStmt
get mssqlBindText(tStmt, 1, field "name")
get mssqlBindNumber(tStmt, 2, 40)
put mssqlStmtQuery(tStmt) into tR
mssqlStmtFree tStmt
```

### `mssqlBindText`

`mssqlBindText(in pStatement as Integer, in pIndex as Integer, in pText as String) returns Boolean`

Binds a text to a parameter of a prepared statement.

- pStatement: A statement handle from `mssqlPrepare`.
- pIndex: The parameter's number: 1 for @p1.
- pText: The value.

Returns: True if it worked.

### `mssqlBindNumber`

`mssqlBindNumber(in pStatement as Integer, in pIndex as Integer, in pValue as Number) returns Boolean`

Binds a number to a parameter of a prepared statement.

- pStatement: A statement handle from `mssqlPrepare`.
- pIndex: The parameter's number: 1 for @p1.
- pValue: The value. It binds as float: for money or decimal values that must stay exact, bind their text with `mssqlBindText`.

Returns: True if it worked.

### `mssqlBindBoolean`

`mssqlBindBoolean(in pStatement as Integer, in pIndex as Integer, in pValue as Boolean) returns Boolean`

Binds a boolean to a parameter of a prepared statement.

- pStatement: A statement handle from `mssqlPrepare`.
- pIndex: The parameter's number: 1 for @p1.
- pValue: The value, as a bit.

Returns: True if it worked.

### `mssqlBindNull`

`mssqlBindNull(in pStatement as Integer, in pIndex as Integer) returns Boolean`

Binds NULL to a parameter of a prepared statement.

- pStatement: A statement handle from `mssqlPrepare`.
- pIndex: The parameter's number: 1 for @p1.

Returns: True if it worked.

### `mssqlBindBlob`

`mssqlBindBlob(in pStatement as Integer, in pIndex as Integer, in pData as Data) returns Boolean`

Binds binary data to a parameter of a prepared statement.

- pStatement: A statement handle from `mssqlPrepare`.
- pIndex: The parameter's number: 1 for @p1.
- pData: The bytes, up to 64 MB. An empty value is refused: bind 0x in SQL instead.

Returns: True if it worked.

```
get mssqlBindBlob(tStmt, 1, URL ("binfile:" & tPath))
```

### `mssqlClearBindings`

`mssqlClearBindings(in pStatement as Integer) returns Boolean`

Unbinds every parameter of a prepared statement.

- pStatement: A statement handle from `mssqlPrepare`.

Returns: True if it worked.

### `mssqlStmtParamCount`

`mssqlStmtParamCount(in pStatement as Integer) returns Integer`

Returns the highest parameter number bound so far.

- pStatement: A statement handle from `mssqlPrepare`.

Returns: The number of the last parameter bound; 0 when none is.

### `mssqlStmtQuery`

`mssqlStmtQuery(in pStatement as Integer) returns Integer`

Runs a prepared statement and keeps its results.

- pStatement: A statement handle from `mssqlPrepare`.

Returns: A result handle, or 0 if it failed (`mssqlLastError` says why, and names a parameter that has no value).

### `mssqlStmtExecute`

`mssqlStmtExecute(in pStatement as Integer) returns Number`

Runs a prepared statement that returns no rows you need.

- pStatement: A statement handle from `mssqlPrepare`.

Returns: How many rows it changed, or -1 if it failed.

### `mssqlStmtFree`

`mssqlStmtFree(in pStatement as Integer) returns nothing`

Frees a prepared statement.

- pStatement: A statement handle from `mssqlPrepare`.

## A long query, a step at a time

### `mssqlQueryStart`

`mssqlQueryStart(in pConnection as Integer, in pSQL as String) returns Integer`

Starts a query that runs while your stack stays responsive.

- pConnection: A connection handle from `mssqlConnect`.
- pSQL: The batch.

Returns: A running-query handle, or 0 if it could not be sent.

The batch is sent and the server works on it while your script runs. Call `mssqlQueryStep` from a timer until it answers 1, then take the result with `mssqlQueryFinish`. The connection runs nothing else meanwhile.

```
on startReport
put mssqlQueryStart(sConn, "EXEC dbo.month_end_report") into sRun
send "stepReport" to me in 50 milliseconds
end startReport
```

### `mssqlQueryStep`

`mssqlQueryStep(in pQuery as Integer, in pMilliseconds as Integer) returns Integer`

Waits a little for a running query's answer.

- pQuery: A running-query handle from `mssqlQueryStart`.
- pMilliseconds: How long to wait, at most 1000; 0 only looks.

Returns: 1 when the server has started answering, 0 while it has not, -1 if the handle is not a running query.

### `mssqlQueryFinish`

`mssqlQueryFinish(in pQuery as Integer) returns Integer`

Takes the result of a running query.

- pQuery: A running-query handle from `mssqlQueryStart`.

Returns: A result handle, or 0 if the batch failed (`mssqlLastError` says why).

Call it once `mssqlQueryStep` has answered 1; called earlier, it waits for the server. The running-query handle is dead afterwards.

### `mssqlQueryCancel`

`mssqlQueryCancel(in pQuery as Integer) returns nothing`

Stops a running query.

- pQuery: A running-query handle from `mssqlQueryStart`.

The server is asked to stop the batch, and the connection is ready for another once this returns. The handle is dead afterwards.

### `mssqlShutdown`

`mssqlShutdown() returns nothing`

Closes everything and unloads nothing: a fresh start for mssqlxt.

Every connection, result, statement and running query is closed and every handle is dead. The next call starts again. Use it when your stack closes, or `mssqlCloseAll` if other stacks may still use connections.
