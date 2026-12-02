# Test baselines (dated results)

## 2026-12-02, master 684baa3 and branch fix/writer-races (writer races)
macOS arm64, Qt 6.8.6, Apple clang 21, debug, `ENABLE_UNQL_NETLOG` + `ENABLE_UNQL_DBLOG`:
- master: TestRegressionCoverage 33, TestFileWriterRotationScenarios 59, TestDummyDelete 3, TestLogPause 3,
  TestMessagesCompression 3, TestTimeUtilsTicking 5, ut_wconfig 4, ut_syslog 4.
- ThreadSanitizer, branch: TestRegressionCoverage (all) 0 reports; TestFileWriterRotationScenarios 3 reports, all on
  a queued `invokeMethod` functor (the test's and the one in `LogWriter::setWriterConfig`), passed through Qt's event
  queue.
- AddressSanitizer + UBSan, branch: no report in any program.

Linux Docker ubuntu:24.04, Qt 6.4.2, GCC 13, debug, same switches:
- AddressSanitizer: TestRegressionCoverage reports a leak of 16 allocations (about 3.3 KB) in the file tests
  (`test_refCountUnderflowOnUnattachedWriter` ... `test_fileRotationStatePreservedAcrossTemporaryLoggers`), on master
  and on the branch: not analysed.
- ThreadSanitizer: about 100 reports for the whole TestRegressionCoverage, on master and on the branch, from objects
  passed through Qt's event queue and from glibc's time zone code; none on library state after the branch.

## 2026-12-02, branch fix/logger-overloads 0ffbde6 (PR #28 and the Logger overloads)
- macOS arm64, Qt 6.8.6, debug, `ENABLE_UNQL_NETLOG` + `ENABLE_UNQL_DBLOG`: TestRegressionCoverage 68,
  TestFileWriterRotationScenarios 62, TestDummyDelete 3, TestLogPause 3, TestMessagesCompression 3,
  TestTimeUtilsTicking 5. Linux Docker (Qt 6.4.2): the same, ut_syslog 11, ut_wconfig 4.
- Release, same switches: Android arm64 emulator (API 36) and iOS 18.5 simulator (x86_64 app under Rosetta):
  TestRegressionCoverage 68, TestFileWriterRotationScenarios 62, ut_syslog 11, no FAIL or SKIP.
- Qt 5.12.8 (Ubuntu 20.04, GCC 9, C++14): the library builds with no switch and with both switches.
