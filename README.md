# UniqLogger

[![Quality Gate Status](https://sonarcloud.io/api/project_badges/measure?project=NetResultsIT_UniqLogger&metric=alert_status)](https://sonarcloud.io/summary/new_code?id=NetResultsIT_UniqLogger)
[![Coverage](https://sonarcloud.io/api/project_badges/measure?project=NetResultsIT_UniqLogger&metric=coverage)](https://sonarcloud.io/summary/new_code?id=NetResultsIT_UniqLogger)
[![Coverage workflow](https://github.com/NetResultsIT/UniqLogger/actions/workflows/coverage.yml/badge.svg)](https://github.com/NetResultsIT/UniqLogger/actions/workflows/coverage.yml)

A Qt-based x-platform logging library with multiple backends and features

The UniQLogger library is a (thread-safe) Qt-based library that allows the logging and monitoring
functionalities for Qt-based projects. You can create various loggers (with different
module names and logging times) and associate them to different logwriters so that the
same messages can be dispatched to various devices (Console, Network, RSysLog, Database, File or Android).

UniqLogger compiles and works on Linux, MacOs, Windows, iOS and Android, other Qt-supported
platforms might work but are untested.

Network writers are clients over TCP connections (with optional TLS encryption)
Console writers can have different colors (currently not on windows)
File writers have the ability to use log-rotation (time and/or size based) and file compression (both zip and gzip)

### Rotated and compressed files
- A rotated file is compressed into `<name>.gz` or `<name>.zip`; a zip archive holds one file, named like the rotated
  log file when it was compressed.
- With `StrictRotation` the archives are renamed at every rotation (`log-1.txt.zip` becomes `log-2.txt.zip`) and are not
  rewritten: the file inside a zip archive keeps the name it had when it was compressed (`log-2.txt.zip` contains
  `log-1.txt`). gzip archives store no name, so `gunzip log-2.txt.gz` gives `log-2.txt`.
- If a compression fails, the rotated file stays uncompressed and keeps its place in the rotation; the failure is
  reported in the log file.
- At start, with time rotation, the files of an earlier run (also compressed ones) are checked against `maxFileNum`:
  the newest `maxFileNum - 1` are kept, so that with the new log file there are `maxFileNum` files, and each other one
  is removed when it is older than the rotation period. With `maxFileNum = 0` none is removed. The files kept are the
  oldest files of the rotation of the new run: each new file of the rotation removes the oldest ones down to
  `maxFileNum` files. Only after several starts within one rotation period can there be more files until the next
  rotation (a file younger than the period is never removed at start). Before 1.4.0 every file older than the rotation
  period was removed at start, whatever `maxFileNum` was (a restart with daily rotation left one or two days of logs),
  and the files kept were never removed while the program ran.
- A file of an earlier run whose date is in the future (the clock went back, as on a device without a battery backed
  clock before it gets the time from the network) is never removed, neither at start nor by the rotation, does not
  count among the `maxFileNum - 1` kept, and is reported with a `WARNING` line "leftover file ... has a date in the
  future". Remove it by hand if the date is wrong; once the clock passes its date, the next start handles it like the
  others. Before 1.4.0 such a file was removed as if it were old.
- When a file writer opens a log file that already holds text for the first time (the program was started again, maybe
  after a crash, and writes to the same file), it first writes a newline and a line of 80 `=` characters, then the
  messages of this run. The newline ends a last line cut by a crash. A second logger on the same writer, or the writer
  woken up from its dormant state, does not write it again; a new writer for the file (after `purgeUnusedWriters()`)
  does. `scripts/flog2dblog.py` skips the separator. Since 1.4.0.

Loggers have different levels of logging and you can be set so that a minimum level has to be achieved
before the actual message gets dispatched to the writers.
- A message with level `LOG_FORCED` is written whatever the accepted level of the logger, also when logging is turned
  off with `setVerbosityAcceptedLevel(UNQL::LOG_OFF)`: use it for the lines every log must have (start, version,
  configuration). It is written with the level name `FORCED`, through `log()` and through `<<`.
- `LOG_MONITOR` is the level of the messages of `monitor()`; written with `log()` or `<<` it is named `MONITOR`.
- Before 1.4.0 both were written with the level name `UNKNOWN`.
- In a streamed message (`<<`), a new level ends the text streamed so far: `logger << "a" << UNQL::LOG_CRITICAL << "b"
  << UNQL::eom` writes "a" at the earlier level and "b" as `CRITICAL`, each once.
- `isLevelEnabled(level)` tells whether a message of that level would be sent to the writers, so a caller can skip
  building expensive arguments. `log()` and `<<` follow the same rule. Console printing (`printToStdOut`,
  `printToQDebug`) does not depend on the level.
- `LOG_OFF` is a value for `setVerbosityAcceptedLevel`, not a level for messages: a message with level `LOG_OFF` is
  never written. Before 1.4.0 `log(UNQL::LOG_OFF, ...)` (or `log()` with the default level `LOG_OFF`) was written with
  the level name `UNKNOWN`, while `<<` with `LOG_OFF` was already dropped.
- Since 1.4.0 a part streamed with `<<` while the level of its message is not enabled and the console printing is off
  is dropped at once, without converting it to text, and `log()` does not format such a message. The arguments are
  still evaluated by C++ before the call: guard expensive ones with `isLevelEnabled()`. A part dropped this way does
  not come back if the accepted level or the console printing changes before the message ends.
- Several threads can stream to one logger: each thread builds its own message. Since 1.4.0 a finished message is
  printed and handed to the writers without holding the logger's lock, so threads that stream are not held up by
  another thread's console output or by a writer that is busy. Messages of different threads can reach the file in
  a slightly different order than the order in which they ended; with a time stamp format with milliseconds two
  neighbouring lines can show times out of order. The messages of one thread keep their order.
- The `printToStdOut` lines of all loggers are printed one at a time, so the lines of different threads are not mixed.
  `printToQDebug` calls `qDebug()` with no lock of the library held: a Qt message handler (`qInstallMessageHandler`)
  can log through any logger, also one that prints to the console.

Types that can be streamed with `<<` (each part is separated by the spacing string):
- text: `const char*`, `QByteArray`, `std::string` and (built with C++17) `std::string_view`, all read as UTF-8; `QString`, `QStringView`,
  `QLatin1String`, `QChar`, `char`, `char16_t` and `const char16_t*`; `QStringList` and the containers below;
- numbers: the integer types, `bool` (`true`/`false`), `float` (6 significant digits) and `double` (15 significant
  digits; before 1.4.0 it was 6, so `1234567.0` was written as `1.23457e+06`);
- pointers: written as an address (`0x7ffd...`, a null pointer as `0x0`); before 1.4.0 they were written as `true`;
- anything a `QVariant` can be built from (for example `QDateTime`), written as `QVariant::toString()`;
- `QList`, `QSet`: the elements; `QMap`, `QHash`: `[ ( key -> value ) ... ]`.
Not supported: a function (for example `Qt::endl`) is written as `true`; `long double` and `enum class` values do not
compile (cast them).

It's also possible to define the timestamp format in order to show milliseconds.

Monitoring is another cool feature of the UniQLogger library, it allows to define a map
of variables (identified by a keyword that must be unique per logger) that can be \i turned on
and off by the UniQLogger monitorVar() method.

There is also a Dbviewer tool to search through db-logged messages and a python script to import file-based
logs into a db.

Each `UniqLogger` instance is identified by a name. The default instance name is `UNQL`.
You can call `setDefaultPrintTag(true)` on a `UniqLogger` instance to enable tag printing for loggers
created afterwards, or call `printTag(true)` directly on a `Logger` to control that logger only.

### Writer Lifecycle and Shared Writers

Log writers (such as `FileWriter`, `ConsoleWriter`, `RemoteWriter`) are managed centrally by each `UniqLogger` instance and shared across loggers targeting the same destination.

- **Dormant State**: When all loggers referencing a writer are destroyed or detached, the writer transitions to a dormant state. The writer synchronously flushes and closes its underlying file or device handles (a network writer that is not connected yet keeps its messages and sends them when the connection is up) and pauses background timers, while preserving its state (such as file rotation counters and previously rotated filenames). A dormant file writer writes its queued messages, including those of a rotation done by its last write, before it closes the file, and its file stays closed until a logger uses it again. If a new logger is subsequently created for the same destination, the dormant writer is transparently reactivated.
- **Resource Reclamation (`purgeUnusedWriters`)**: If an application creates loggers with dynamic, non-reusable file paths and wants to reclaim memory from dormant writers, it can call `UniqLogger::purgeUnusedWriters()`. Active writers with attached loggers are untouched.
- **Flushing Writers (`flushAllWriters`)**: Calling `UniqLogger::flushAllWriters()` synchronously requests all registered writers to flush any queued messages. A network writer does not wait for its connection to the server: messages queued before the connection is up are sent when it is.

### Log files on network shares (Windows)

- A UNC path (`\\server\share\app.log` or `//server/share/app.log`) works like a local path, rotation and the
  removal of old files included.
- Two `UniqLogger` instances or two processes writing the same file keep all their lines: each message is written at
  the current end of the file.
- If the connection to the share drops, Windows keeps the open file and reconnects it: with the share removed for 5 s
  and for 70 s, no message was lost and logging did not block.
- Checked with a share on the same machine (`\\localhost`, Windows 11, Qt 6.8.6). Not checked: a share on another
  machine, other SMB servers (Samba, NAS devices), other clients writing the same file, longer interruptions.
- See "When the log file cannot be written" below for what happens when the share stays unreachable.

### When the log file cannot be written

- When a write fails (disk full, quota, a network share or removable disk that is gone, an I/O error), the messages
  that were not written stay queued, the file is closed, and the writer opens it again at its next flush (every
  `writerFlushSecs`, default 5 s) and writes them, in order. Since 1.4.0; before, they were lost without a report and a
  broken file stayed open.
- The log gets one `CRITICAL` line "Cannot write to logfile ..." at the first failure and one line "Writing to logfile
  ... again" when writing works again. A message written only in part when the failure happened is written again
  whole, so a cut copy of it can appear before the complete one.
- A file that cannot be opened at all (a missing folder, no permission, a read-only file system) is retried at every
  flush in the same way, with one `CRITICAL` line "Cannot open logfile ..." and one line "Writing to logfile ... again"
  when it can be written.
- While the file cannot be written, the queued messages stay in memory: about 1 KB per message of 100 to 120
  characters (measured on macOS, 64-bit). A writer holds at most `WriterConfig::maxMessageNum` messages, default
  100000 (about 100 MB): when the queue is full the oldest messages are dropped, and the file writer writes one
  `WARNING` line about it after its next complete write. `maxMessageNum = 0` means no limit. Before 1.4.0 the default
  was 0, so a writer that could not write (also a network writer whose server is down) kept every message in memory.
- The limit also applies to a writer that works: its queue is emptied every `writerFlushSecs` seconds, so messages are
  dropped above about `maxMessageNum / writerFlushSecs` messages per second (20000 with the defaults, 2000 with
  `writerFlushSecs = 60`). An application that logs faster sets `maxMessageNum` higher, or to 0.

### Log files removed, renamed or rotated by other tools (Linux, macOS)

- Since 1.4.0, if the log file is removed or renamed while the logger has it open (an administrator removing it to free
  space, a cleanup script, `logrotate` without `copytruncate`), the writer notices at its next flush and creates the file
  again at its name, with an INFO line "Log file ... was removed or replaced". Before, it kept writing into the removed or
  renamed file: nothing could be read, and the space of a removed file was not freed until the program stopped.
- `logrotate` with `copytruncate` works: the file is cut in place and the next lines are written from its start.
- `logrotate` and the writer's own rotation (`maxFileSize`, `timeRotationPolicy`) should not both rotate the same files.
- On Windows another process cannot remove or rename the file while it is open.

### Log files on NFS (Linux)

- With a `hard` NFS mount (the default), a write to an unreachable server does not fail: it waits until the server is
  back. The writer holds the lock of its message queue while it writes, so every thread that logs to a logger using that
  writer (`log()`, `<<`, `flush()`) waits too: the application stops while the server is unreachable.
- With a `soft` mount the write fails after the mount's timeout and the file writer keeps the messages and retries, as
  above; `soft` mounts can lose data of other programs, see `nfs(5)`.
- Keep log files on a local disk where possible. This is read from the code and from how NFS works; it was not tested
  with an NFS server.

### Text encoding

Pass message text to `log("%s", ...)` and to `<< const char*` as UTF-8. For `QString` arguments use `qUtf8Printable()`, not `qPrintable()` or `toLatin1()`.

- File, network and syslog output is UTF-8 since 1.4.0. Before, it was Latin-1, and characters outside Latin-1 were written as `?`.
- ASCII output is unchanged. No BOM is written, except at the start of a syslog message body that contains
  non-ASCII characters, as RFC 5424 requires.
- A log file written by an older version and appended to by 1.4.0 contains both encodings.
- The console writer uses the local 8-bit encoding: UTF-8 on Unix-like systems (with Qt 5: the encoding of the locale),
  the ANSI code page on Windows, where characters missing from it become `?` or a similar letter (`Ω` becomes `O`).
- The database writer stores text as before.
- A message formatted by `log()` is cut after `UNQL_ERRMSG_SIZE - 2` bytes (4998). Since 1.4.0 the cut never splits a
  UTF-8 character: a character that does not fit is left out whole.

### Syslog

The syslog writer (`createRSyslogLogger`, `getRSyslogWriter`) sends RFC 5424 messages since 1.4.0.

- Over UDP each datagram holds one message, without a trailing CR LF (RFC 5426). Over TCP and TLS each message is
  preceded by its length in bytes and a space (octet counting, RFC 6587 and RFC 5425); before, messages ended with CR LF.
- The TIMESTAMP carries the UTC offset. It is the time of the message when the logger uses its default time stamp
  format; when a custom format is set with `setTimeStampFormat()`, it is the time of sending.
- HOSTNAME, APP-NAME, PROCID and MSGID contain only printable US-ASCII: spaces and other characters become `_`, and
  the fields are cut to the lengths of the RFC (255, 48, 128, 32). An empty field is sent as `-`.
- The facility must be 0-23. Another value is reported with `UnqlErrorImpossibleToCreateWriter` in `ok`, but the
  logger is created and works: a new writer uses facility 1 (user-level messages), an existing writer for the same server
  keeps its facility; the writer sends a warning message.

### Performance

`docs/performance.md` compares the file logging of 1.2.2, 1.3.1 and 1.4.0 under low, medium and high load on macOS
and Linux. Under high load 1.4.0 logs more messages per second and has far fewer very slow calls, but its typical
call is slower than in 1.3.1.

Refer to lib/00-Compile file for compilation instructions

In the example folder there is a sample app project that can be compiled to show the library features
In the tests folder there are some unit and functional tests 

License is LGPL-2.1, if you need a commercial license, feel free to contact us.

Contributors are welcome :)
