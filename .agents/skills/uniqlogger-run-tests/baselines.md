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
