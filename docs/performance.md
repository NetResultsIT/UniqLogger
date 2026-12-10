# File logging performance

How fast a thread can log to files, compared between releases. Measured on 2026-12-09.

## Versions
| Label | Code |
|---|---|
| 1.2.2 | tag `1.2.2` |
| 1.3.1 | commit 6867ea6 ("version bump to 1.3.1"; not tagged) |
| 1.4.0 dev | master at 18d4478 (#29 to #33) |

Master before #33 (435f650) gave the same results as 18d4478 within the noise: the locking added by #33 costs
nothing measurable.

## Method
- Release builds of the library, file writer only (no optional writers). Each version is measured with a benchmark
  program built against its own headers.
- One `UniqLogger` instance, 3 log files, one logger per file; the application threads are spread over the loggers.
- Each message is streamed:
  `logger << UNQL::LOG_INFO << "request" << i << "done in" << 12.5 << "ms status" << "OK" << UNQL::eom;`
- `WriterConfig` defaults (flush every 5 s, no rotation) with `maxMessageNum = 0`, so that no version drops messages
  (1.4.0 limits the queue to 100000 messages by default).
- Profiles:

| Profile | Application threads | Rate | Messages |
|---|---|---|---|
| low | 3 | 200 msg/s each (600 msg/s) | 10 s |
| medium | 6 | 2000 msg/s each (12000 msg/s) | 10 s |
| high | 12 | as fast as possible | 100000 each (1.2 million) |

- Each profile ran with 1, 2 and 3 writer threads (`UniqLogger::instance(name, threads)`), 3 rounds, the order of the
  versions changed every round; the tables give the median of the rounds.
- Measured: the time of each logging call in the application thread (median, p99, p99.9, maximum), the throughput,
  the CPU time per message, the peak memory of the process. After each run the lines in the files were counted: no
  run lost a message.
- Machines: Apple M4 Max with macOS and Qt 6.8.6; AMD Ryzen 9 5900X with Linux (Gentoo, GCC 16) and Qt 6.8.6, local
  disk.

## Results
The number of writer threads (1, 2 or 3) makes no difference in any profile: a writer writes every 5 s and one
thread keeps up with three files. The cost is in the logging thread (formatting and handing the message to the
writer). The tables give the runs with 1 writer thread.

### High load (12 threads, as fast as possible)
macOS (M4 Max):

| | 1.2.2 | 1.3.1 | 1.4.0 dev |
|---|---|---|---|
| Throughput | 573,000 msg/s | 578,000 msg/s | 995,000 msg/s |
| Call, median | 4.0 µs | 3.9 µs | 7.7 µs |
| Call, p99 | 233 µs | 232 µs | 55 µs |
| Call, p99.9 | 387 µs | 392 µs | 87 µs |
| CPU per message | 11.4 µs | 11.3 µs | 10.2 µs |
| Peak memory | 574 MB | 792 MB | 794 MB |

Linux (Ryzen 9 5900X):

| | 1.2.2 | 1.3.1 | 1.4.0 dev |
|---|---|---|---|
| Throughput | 281,000 msg/s | 281,000 msg/s | 313,000 msg/s |
| Call, median | 11.4 µs | 11.1 µs | 33 µs |
| Call, p99 | 41 µs | 40 µs | 198 µs |
| Call, p99.9 | 10.7 ms | 10.8 ms | 0.37 ms |
| Call, maximum | 100 ms | 107 ms | 36 ms |
| CPU per message | 8.1 µs | 8.3 µs | 6.8 µs |
| Peak memory | 432 MB | 536 MB | 540 to 600 MB |

- Throughput: +73% on macOS, +12% on Linux, from #32 (the console and the writers are no longer called under the
  lock of the stream).
- The slow calls are much rarer: on Linux one call in a thousand waited more than 10 ms before, 0.4 ms now.
- The typical call is slower: the median doubles on macOS and triples on Linux, and the Linux p99 grows from 40 to
  200 µs. The calls are more even: slower on average, with far fewer very long waits.
- Peak memory is the queue holding up to 5 s of messages (about 1.2 million here). It grew from 1.2.2 to 1.3.1,
  before the 1.4.0 work; the cause has not been measured. With the 1.4.0 default `maxMessageNum` of 100000 the queue
  stays bounded, but this load would then drop messages (see `maxMessageNum` in `WriterConfig.h`).

### Low and medium load
| Profile | | 1.2.2 | 1.3.1 | 1.4.0 dev |
|---|---|---|---|---|
| low, macOS | call median / p99 | 14.9 / 63 µs | 14.8 / 70 µs | 16.2 / 66 µs |
| low, Linux | call median / p99 | 4.2 / 10 µs | 4.3 / 10 µs | 4.6 / 10 µs |
| medium, macOS | call median / p99 | 13.5 / 62 µs | 14.1 / 59 µs | 12.5 / 54 µs |
| medium, Linux | call median / p99 | 11.1 / 24 µs | 9.3 / 25 µs | 7.3 / 19 µs |

- Low load: the versions are equal within the noise, also in CPU time and memory.
- Medium load: 1.4.0 dev is slightly faster. The longest call of a run is the same for every version (about 20 ms on
  macOS, 8 ms on Linux): a thread that logs while the writer writes its 5 s of messages.

## Not measured
Slow or network disks, rotation and compression, `log()` with printf arguments, the console, network, syslog and
database writers, Windows, Android and iOS.
