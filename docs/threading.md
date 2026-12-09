# Threading and locking

For people who change UniqLogger: what runs on which thread, which mutex guards what, and the order in which the
mutexes may be taken. The rules for agents are in skill `uniqlogger-dev-workflow`, section 8.

## Threads
- **Caller threads**: the application's threads create loggers, log messages and call `flush()`.
- **Writer threads**: each `UniqLogger` instance owns a thread pool (`NRThreadPool`). Its size is fixed by the first
  `UniqLogger::instance(name, nthreads)` call for that name. Each writer is moved to one thread of the pool, where its
  `QTimer` calls `writeToDevice()` every `writerFlushSecs` seconds (default 5). The timer is started and stopped
  through `QMetaObject::invokeMethod` with the slot names `priv_startLogTimer` and `priv_stopLogTimer`.
- **Where a write runs**: `Logger::flush()` and `UniqLogger::flushAllWriters()` call `writeToDevice()` on the calling
  thread, so a file writer can be written by its own thread and by a flushing thread at the same time
  (`FileWriter::m_writeMutex` makes that one at a time). `RemoteWriter::flush()` and `LogWriter::setWriterConfig()`
  called from another thread, instead run on the writer's thread and wait for it
  (`Qt::BlockingQueuedConnection`).

## Writers: sharing and lifetime
- Each instance keeps a registry of its writers with a use count (`m_DevicesMap`): 1 means dormant (no logger), each
  logger using the writer adds 1. Loggers of the same instance with the same destination share one writer.
- `create*Logger` finds or creates the writer and counts the new logger in one locked section. The public
  `get*Writer` does not count anything: until `addWriterToLogger`, the writer can be reconfigured or purged.
- When the last logger is detached, the writer becomes dormant: it writes its queue, closes its file or device,
  stops its timer and keeps its rotation state; the next logger reactivates it.
- `purgeUnusedWriters()` deactivates the dormant writers and deletes them with `deleteLater()` on their pool thread,
  so the deletion happens after the call returns. For example a `DbWriter` deletes its database handler, whose own
  logger keeps `NRDBH.log` open, only then.
- Two `UniqLogger` instances never share a writer: two instances logging to one file use two writers on that file.
  Every write goes to the end of the file on all platforms (on Windows the file writer passes each message to
  `WriteFile` with the end-of-file offset, because Qt's `QIODevice::Append` moves to the end only when the file is
  opened), so their lines are kept; but the two writers rotate the file independently, so do not use rotation settings for a file
  shared by two instances.

## Mutexes
All are `QMutex`, none recursive: a thread that takes one it already holds deadlocks.

| Mutex | One per | Guards | Taken by |
|---|---|---|---|
| `UniqLogger::gmuxUniqLoggerInstance` (static) | process | the map of named instances; the default formats of each instance (time stamp format, encasing and spacing characters) | `instance()`, `setTimeStampFormat`, `setEncasingChars`, `setSpacingChar`. `createLogger` reads the defaults without it (open item) |
| `UniqLogger::muxDeviceCounter` | instance | the writer registry `m_DevicesMap` (writers and use counts), so a writer is not configured, activated, deactivated or purged by two threads at once | `priv_get*Writer` (find or create, `setWriterConfig`, take the reference; released before `priv_startWriter`), `registerWriter` and `unregisterWriter` (from `addWriterToLogger`, `removeWriterFromLogger` and a `Logger` destructor through `writerFinished`; the last detach runs `deactivateWriter` under it), `flushAllWriters`, `purgeUnusedWriters`, `~UniqLogger`. Never on a writer thread |
| `UniqLogger::muxMonitorVarMap` | instance | the monitored variables `m_VarMonitorMap`, shared with its loggers | `addMonitorVar`, `changeMonitorVarStatus`, `delMonitorVar`; `Logger::monitor` (through its `muxMonitorVar` pointer), held while it dispatches the message |
| `Logger::muxMessages` | logger | the stream buffers of each calling thread, `m_bufferedStreamMessages` | `operator<<` (the check whether a part is used, its conversion for the library's own types, the append) and `dispatchBufferedMessages` (only while it takes the buffer: the console output and the dispatch to the writers run without it). A leaf: nothing else is taken while it is held |
| console mutex (file-static in `Logger.cpp`) | process | the `std::cout` output of `printToStdOut`: one line at a time across all loggers | `Logger::printAlsoToConsoleIfRequired` (stream path and `log()`), only around the write to `std::cout`. A leaf. `qDebug()` (`printToQDebug`) is called without it, so the Qt message handler runs with no lock of the library held and can log through any logger |
| `Logger::muxDevices` | logger | the logger's writer list `m_logDeviceList` | `addLogDevice`, `removeLogDevice`, `dispatchMessage` (held while it calls `appendMessage`), `Logger::flush` (held while it calls each writer's `flush()`). `~Logger` reads the list without it (open item) |
| `LogWriter::mutex` | writer | the message queue `m_logMessageList`; in `FileWriter` also opening, writing and closing `m_LogFile`, and the compression of a rotated file | `appendMessage` (any thread), `compressMessages`, each writer's `writeToDevice`, the idle MARK of a timer tick; `FileWriter::changeOutputFile`, `priv_writeLocked`, `priv_closeFile` |
| `FileWriter::m_writeMutex` | file writer | the file, the rotation state and the dormant flag `m_isDormant`: one write-and-rotate at a time | `writeToDevice` (timer tick and flushing threads), `setOutputFile`, `stopLogging`, `activateWriter`, `deactivateWriter`; `priv_writeLocked`, `priv_closeFile`, `changeOutputFile` and the rotation functions assume it is held |
| `ConsoleWriter::m_consoleMux` (static) | process | `std::cerr`: one message (color code, text, reset) at a time across all console writers | `ConsoleWriter::write` |

Lock order, outer first; take them only in this order:
`muxDeviceCounter` or `muxMonitorVarMap` (never both), then `Logger::muxDevices`, then `FileWriter::m_writeMutex`, then
`LogWriter::mutex`, then `ConsoleWriter::m_consoleMux`. `gmuxUniqLoggerInstance`, `Logger::muxMessages` and the
console mutex of `Logger.cpp` are never held together with another one (since 1.4.0 for `muxMessages`, which was held
while a finished message was dispatched). `muxDeviceCounter` and `muxDevices` are not nested today (`addWriterToLogger`
releases one before taking the other). The mutexes inside `NRThreadPool` and the file compressor (dependencies) are not
listed.

## Rules for changes
- Never take `muxDeviceCounter` on a writer thread: `get*Writer` holds it while `setWriterConfig` waits for the writer
  thread, so that thread would wait forever.
- Never block a writer thread (no `waitFor*`): other writers share it, and `RemoteWriter::flush()` callers wait for it.
- `LogWriter::mutex` is not recursive: the rotation code takes it itself (`appendMessage`, `changeOutputFile`), so do
  not call those while holding it.
- Do not rename `priv_startLogTimer` or `priv_stopLogTimer`: they are called by name.
- Check a threading change with ThreadSanitizer (skill `cpp-diagnostics`). Qt is not instrumented, so calls handed
  from one thread to another through Qt's event queue appear as false reports.

## Known open items
Data still read or written without its lock: the default formats read by `createLogger`, the writer list read by
`~Logger`, the `bool` set by `pauseLogging`, and the `WriterConfig` fields written by `setSleepingMilliSecs` and
`setMaximumAllowedMessages` from any thread.

A writer holds its `mutex` while it writes (`FileWriter::priv_writeLocked`), and `appendMessage` takes the same mutex:
every thread that logs to that writer waits while a write is in progress. A write that blocks (a `hard` NFS mount
whose server is unreachable, a stalled disk) stops every thread that logs to it; see `README.md`, "Log files on NFS".
Writing outside the lock (take the queue, write, put back what was not written) is a concurrency change.
