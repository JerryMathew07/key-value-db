# Key-Value Database

[![Build and test](https://github.com/JerryMathew07/key-value-db/actions/workflows/ci.yml/badge.svg?branch=main&event=push)](https://github.com/JerryMathew07/key-value-db/actions/workflows/ci.yml)

A single-threaded C++17 key-value database with a command-line interface,
append-only persistence, CRC32 record validation, startup recovery, and
manual log compaction.

## Features

- SET, GET, and DEL operations backed by an in-memory hash map.
- Binary log records with length-prefixed keys and values.
- CRC32 checksums for detecting record corruption.
- Synchronous log writes before updating the in-memory store.
- Startup replay to reconstruct the database.
- Recovery by truncating an incomplete final record.
- Manual compaction that retains only current key-value pairs.
- Automated tests built with CMake and run through CTest.
- GitHub Actions workflow that builds and tests the project.

## Requirements

- Linux
- A C++17 compiler
- CMake 3.16 or newer
- Make or another supported CMake build tool

The project uses POSIX file operations and has no third-party library
dependencies.

On Ubuntu:

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake
```

## Build

From the repository root:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build --parallel 2
```

## Run

Provide a database file path:

```bash
./build/kvdb demo.kvlog
```

If the file does not exist, the application creates it. Its parent
directory must already exist.

To reopen the database, run the application with the same path.

The database filename must not be a symbolic link, including a dangling
link. An existing database must be a regular file with only one hard link.
Unsupported paths are rejected before recovery can modify the log.

## Commands

| Command | Behavior |
|---|---|
| `SET key value` | Insert a key or replace its value. |
| `GET key` | Print the value, or `NOT FOUND`. |
| `DEL key` | Delete a key; print `OK` or `NOT FOUND`. |
| `COMPACT` | Rewrite the log using the current database contents. |
| `EXIT` | Exit the application. |

Commands are case-sensitive. CLI keys must be nonempty and contain no
whitespace. Values must be nonempty and may contain spaces.

The CLI does not implement quoting or escape sequences. For example,
`SET greeting Hello world` stores `Hello world` without requiring quotes.
Leading whitespace before the value is skipped.

The underlying C++ store and record format also support empty strings
and embedded null bytes; the text CLI does not expose every possible
binary key or value.

Example session:

```text
> SET name Jerry
OK
> SET name Mathew
OK
> GET name
Mathew
> SET city Buffalo
OK
> DEL city
OK
> GET city
NOT FOUND
> COMPACT
OK
> EXIT
```

Reopening the same database preserves `name` as `Mathew`, while `city`
remains absent.

## Persistence and recovery

For a SET or a DEL of an existing key, the database:

1. Encodes the operation as a binary record.
2. Appends the record to the log.
3. Calls fsync on the log file.
4. Updates the in-memory store.

Deleting a missing key does not append a record.

At startup, records are validated and replayed in order. Later SET
records replace earlier values, and DEL records remove keys.

If EOF occurs partway through the final record, recovery truncates the
log to the end of the last valid record and synchronizes the truncated
file. An invalid complete header or a complete record with a checksum
mismatch causes startup to fail.

Recovery does not repair arbitrary corruption. A damaged length field
can also make a record appear incomplete; a truncated record cannot
always be distinguished from corruption.

If a mutation or compaction fails inside the database's guarded
operation, that Database instance rejects subsequent operations.
The CLI reports the error and exits. A failed operation may already
have reached the log, so failure does not guarantee rollback.

Durability depends on the filesystem and storage device honoring
synchronization requests.

## Log format

Each record contains:

| Field | Size |
|---|---|
| Magic marker: `KVD1` | 4 bytes |
| Operation: SET = 1, DEL = 2 | 1 byte |
| Key length | 4 bytes |
| Value length | 4 bytes |
| Key | Variable |
| Value | Variable |
| CRC32 checksum | 4 bytes |

Lengths and checksums use little-endian encoding.

The header is 13 bytes. Total record size is:

```text
17 + key length + value length
```

DEL records have an empty value. The checksum covers the header, key,
and value, excluding the checksum field itself.

CRC32 detects accidental corruption; it is not cryptographic
authentication.

## Compaction

Updates and deletions leave historical records in the append-only log.

COMPACT writes one SET record per live key into a temporary file in
the database's directory. The temporary log is synchronized and closed,
then renamed over the original log. The parent directory is synchronized
before the database reopens its writer.

Compaction runs synchronously and blocks command processing until it
finishes. It requires additional disk space for the replacement log.

A process crash can leave a temporary `.compact-*` file. Startup uses
the requested database file and does not automatically remove these
temporary files.

## Code organization

| Component | Responsibility |
|---|---|
| `key_value_store` | Store and retrieve values in memory. |
| `command_parser` | Validate and parse CLI commands. |
| `checksum` | Calculate CRC32 checksums. |
| `log_record` | Encode and decode binary records. |
| `file_io` | Synchronize file descriptors and directories. |
| `log_writer` | Own the log descriptor and append records. |
| `log_replay` | Validate records and rebuild the store. |
| `log_recovery` | Open and replay the log, then repair an incomplete tail. |
| `log_compaction` | Write and install a compacted log. |
| `database` | Coordinate persistence and in-memory operations. |
| `main.cpp` | Handle command-line input and output. |

## Tests

```bash
ctest --test-dir build --output-on-failure
```

Eight test suites cover the store, command parser, record encoding,
log writing, replay, recovery, database operations, and compaction.

Tests include malformed records, checksum validation, incomplete tails,
reopening databases, descriptor ownership, and selected compaction
failure cases. They do not simulate every filesystem failure or an
actual power loss.

GitHub Actions builds the project and runs the tests on pushes and
pull requests.

## Limitations

- Only one process may access a database file at a time. File locking
  is not implemented.
- All live keys and values must fit in memory.
- Startup replays the entire log.
- Each logged mutation performs a synchronous write.
- Compaction is manual and temporarily requires another log file.
- No transactions, networking, concurrent access, or encryption.
- Database files are intended to be application-managed, not edited
  externally while the database is running. Do not create additional
  links to the file or replace its path while it is open.
