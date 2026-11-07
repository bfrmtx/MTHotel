# The cpp subdirectory

Here is a collection of files and software **NOT** depending on Qt.

## SQLite handler

`sqlite_handler.hpp` is a move-only, header-only SQLite wrapper. Its existing
vector-based read methods and calibration-statistics writer remain available.
The connection and prepared statements are privately owned and automatically
released. `is_open()` reports whether a connection is retained.

Reads open the database read-only. Reads and inserts close their connection by
default; passing `false` retains it until `close()`, a query error, destruction,
or a change of open mode. Keep a transaction's operations in read-write mode:
the read methods switch to read-only and therefore end an existing write
connection. `vacuum()` opens read-write and retains the connection.

Numeric reads use native SQLite numeric values or fully parsed numeric text.
Text parsing is locale-independent and allows surrounding ASCII whitespace and
a leading `+`. NULL, BLOB, malformed text, out-of-range and non-finite numbers
throw exceptions. Integer reads reject fractions; unsigned reads reject negative
values. Calibration-statistics inserts also reject non-finite values.

Single-, two- and three-column readers require exactly that many columns,
including when a query returns no rows. String tables retain the historical
`"NULL"` representation for SQL NULL; single-string reads reject SQL NULL but
accept the literal text `"NULL"`. Text values preserve embedded NUL bytes.
Multiple SQL statements are supported; embedded NUL characters in SQL,
identifiers or database paths are rejected instead of silently truncating them.

`test_sqlite_handler` covers these contracts. It can also read the repository's
databases without modifying them when passed the `cpp/data` directory.
