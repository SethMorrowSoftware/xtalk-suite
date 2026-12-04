# Getting started with mssqlxt

mssqlxt connects a stack to Microsoft SQL Server or Azure SQL Database. Every call is in
[api-reference.md](api-reference.md); this page is the order to learn them in.

## Installing

Install the extension package. Its folder for your platform holds TWO libraries, and both must
stay together: `mssqlxt.<ext>` (the one the binding loads) and `freetds.<ext>` (FreeTDS, the
part that speaks to the server, which mssqlxt loads from its own folder). Check with:

```livecodescript
if not mssqlIsLoaded() then answer mssqlLastError()   -- names the folder it looked in
put mssqlLibraryVersion()                              -- mssqlxt ABI 1; freetds v1.5.9
```

## Connecting

```livecodescript
put mssqlConnect("sql.example.com", "reports", tPassword, "Sales", empty) into sConn
if sConn is 0 then answer mssqlLastError()
```

- **The server** is a host name or address. A port other than 1433 goes after a comma, as SQL
  Server's own tools write it: `"10.0.0.5,14330"` (or the `port=` setting). A named instance
  (`host\instance`) needs the SQL Server Browser service; giving its port is more reliable.
- **The login** is a SQL Server login (a user name and password the server keeps). Windows
  logins, Kerberos and Azure Active Directory logins are not supported.
- **The database** may be empty, for the login's default database. For Azure SQL give it:
  Azure does not let a connection change database afterwards.
- **Settings**, one `name=value` a line:

| Setting | Values | Default |
|---|---|---|
| `encrypt` | `off`, `request`, `require`, `strict` | `require` |
| `port` | 1 to 65535 | 1433 |
| `login_timeout` | seconds to wait for the login | 15 |
| `query_timeout` | seconds this connection waits for any answer; past it the query is cancelled and fails, and the connection stays open; 0 waits for ever | 0 |
| `app` | the name the server shows for the connection | `mssqlxt` |
| `read_only` | `true` asks for a read-only connection (an availability group's read replica) | off |
| `language` | a SQL Server language name, such as `us_english` | the login's |

A setting mssqlxt does not know, or a value it cannot read, refuses the connection with its
name, rather than connecting in a way you did not ask.

**Encryption.** With `require` the login and everything after it travel over TLS, and a
server that cannot encrypt is refused; the server's certificate is not checked, as with
`TrustServerCertificate=yes` in Microsoft's drivers. `strict` is TDS 8 (SQL Server 2022 and
Azure): TLS before anything else, and the certificate checked against OpenSSL's default
trust store. A Linux system has one; elsewhere, and for a server with a self-signed
certificate, `strict` is refused. `request` encrypts if the server can; `off` sends the
password protected but everything after it in the clear, so use it only on a network you
trust.

Every value comes back as UTF-8 text, and every text you send goes as Unicode.

## Running SQL

```livecodescript
put mssqlQueryText(sConn, "SELECT name, city FROM dbo.customers ORDER BY name", 1) into field "list"
get mssqlExecute(sConn, "UPDATE dbo.orders SET shipped = 1 WHERE id = 42")   -- rows changed, or -1
```

`mssqlQueryText` gives one line a row and a tab between fields (1 adds a heading line, 2
writes NULL as `NULL`); a tab or return inside a value becomes a space there. When a batch
has several SELECTs it returns the last one's rows. `mssqlExecute` returns how many rows the
batch changed.

`GO` is not SQL: it is the word SQL Server's tools split a script at. Send each part on its
own.

## Reading a result value by value

```livecodescript
put mssqlQuery(sConn, "SELECT id, name, price FROM dbo.products; SELECT count(*) FROM dbo.products") into tR
repeat with i = 1 to mssqlResultRowCount(tR)
   put mssqlResultValue(tR, i, 2) & tab & mssqlResultNumber(tR, i, 3) & return after tList
end repeat
get mssqlResultSelect(tR, 2)              -- the second result set
put mssqlResultValue(tR, 1, 1) into tCount
mssqlResultFree tR
```

Rows, columns and result sets count from 1. `mssqlResultColumnName` and
`mssqlResultColumnType` describe a column (`nvarchar(50)`, `decimal(10,2)`, `datetime2`).
What a value looks like as text:

| SQL Server type | Text |
|---|---|
| int, bigint, smallint, tinyint | digits (a bigint is exact as text; as a number it is a double) |
| decimal, numeric, money | digits with the column's scale: `1.50`, `12.3450` |
| float, real | as short as reads back the same: `0.1` |
| bit | `true` or `false` |
| date, time, datetime, datetime2, smalldatetime | `2026-11-30`, `13:14:15.5`, `2026-11-30 12:34:56.789` |
| datetimeoffset | `2026-01-02 03:04:05 +05:30` |
| char, varchar, nchar, nvarchar, text, ntext, xml | the text |
| binary, varbinary, image | `0x` and hex digits |
| uniqueidentifier | `A0EEBC99-9C0B-4EF8-BB6D-6BB9BD380A11` |

NULL is empty; `mssqlResultIsNull` tells it from an empty text. `mssqlResultNumber` gives a
number (1 for a true bit) and 0 for NULL or text that is not a number.

## Values from users: prepared statements

Never join a value a user typed into SQL. Name parameters `@p1`, `@p2`... and bind them:

```livecodescript
put mssqlPrepare(sConn, "INSERT INTO dbo.notes (author, body, created) VALUES (@p1, @p2, @p3)") into tStmt
get mssqlBindText(tStmt, 1, field "author")
get mssqlBindText(tStmt, 2, field "body")
get mssqlBindText(tStmt, 3, "2026-11-30 09:00:00")
if mssqlStmtExecute(tStmt) is -1 then answer mssqlLastError()
mssqlStmtFree tStmt
```

A statement runs through SQL Server's `sp_executesql`: a bound value is a value, never SQL,
and the server keeps one plan for every run. A text binds as `nvarchar(max)`, a number as
`float`, true or false as `bit`, binary data as `varbinary(max)`, and SQL Server converts
them to the column's type. Bind a money or decimal value that must stay exact as text. A
statement can be bound and run again as often as you like; `mssqlClearBindings` forgets the
values.

## Long queries

`mssqlQueryText` and `mssqlQuery` wait for the whole answer. For a report that takes a while,
send it and look for the answer from a timer:

```livecodescript
on runReport
   put mssqlQueryStart(sConn, "EXEC dbo.month_end_report") into sRun
   send "checkReport" to me in 50 milliseconds
end runReport

on checkReport
   get mssqlQueryStep(sRun, 20)       -- 1 answered, 0 not yet, -1 refused
   if it is 0 then
      send "checkReport" to me in 50 milliseconds
   else if it is 1 then
      put mssqlQueryFinish(sRun) into sResult
   end if
end checkReport
```

The connection runs nothing else meanwhile; `mssqlQueryCancel` asks the server to stop. For
two things at once, open two connections.

## Messages and errors

A call that cannot do what it was asked returns 0, -1, false or empty, and `mssqlLastError`
says why, in the server's words when the server said something ("Login failed for user",
"Invalid object name 'dbo.custmers'"). Nothing throws, except the ABI check when the binding
and the library come from different releases. `PRINT` output and other notices collect for
`mssqlMessages`, which hands them over once.

A connection whose network went away answers false to `mssqlIsOpen`: close it and connect
again.

## The limits

- 4095 handles of all kinds at once; 64 settings; 2000 parameters a statement.
- A value of up to 64 MB comes back whole (the connection sets `TEXTSIZE` to that); a result
  text over 256 MB is refused.
- 1000 result sets a batch.
- Close what you open, and call `mssqlCloseAll` when your stack closes.
