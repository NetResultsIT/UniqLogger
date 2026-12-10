---
name: uniqlogger-run-tests
description: How to build and run the UniqLogger tests (the small unit tests in lib/ut and the functional Qt Test programs in tests), which ones depend on config.pri switches or on time, how to read the output, and how to add a test. Use when you must run the tests, check a baseline before a change, or write a test for a fix.
---

# Running the UniqLogger tests

All tests are Qt Test programs built with qmake. They link the built library, so build the library first with skill
`uniqlogger-build` (same Qt, same `lib/config.pri`, same debug or release) and keep `lib/last_build` current.
`QT_ROOT` and `UNQL_SRC` are defined in the Local environment section of `uniqlogger-build`.

## 1. Two groups
- `lib/ut` (project `lib/ut/unql-ut.pro`, a `subdirs` project): unit tests of one class each
  (`ut_wconfig` for `WriterConfig`, `ut_syslog` for the syslog message factory). They link `lib/last_build`.
- `tests` (project `tests/tests.pro`): functional tests that create loggers and writers, write files in the
  current folder and check them. One folder per program: every `tests/Test*` folder has its own `.pro` and one
  `tst_*.cpp`. `tests/tests_common.pri` holds the library path and the macOS rpath.
  - `TestRegressionCoverage` is the broad regression test of the public behavior (instances, shared and dormant
    writers, tags, rotation state, network and database writers). Add regression tests for fixes there.
  - `TestFileWriterRotationScenarios` subclasses `FileWriter` and drives the rotation with injected dates, so it
    does not wait for real time.

## 2. Build and run
From a build folder outside the source (`$UNQL_SRC/tests/build/<kit>` is git-ignored):
```
$QT_ROOT/macos/bin/qmake -o Makefile ../../tests.pro -spec macx-clang CONFIG+=debug
make -j8
```
Run each program from its own folder in the build tree (the tests write their files in the current folder):
`cd TestLogPause && ./TestLogPause`. One test function: `./TestRegressionCoverage <function name>`.
`CONFIG += testcase` is set, so `make check` should run them all (not verified).
- Use the same build type as the library: debug links `libUniqLogger_debug` on macOS and `libUniqLogger_d` on
  Linux; release links `libUniqLogger`. `tests_common.pri` adds the library folder and the rpath only on macOS and
  Windows: on Linux you may need `LD_LIBRARY_PATH` and `-L` (not verified).
- On Windows the tests compile the internal classes they need into the test, because the DLL does not export them.
- Windows command line (`cmd`, nmake), traps seen 2026-12-02 with MSVC 2022 and Qt 6.8.6:
  - in a one-line `cmd /c "... & ..."`, `%PATH%` is expanded before `vcvars64.bat` runs, so a later
    `set PATH=...;%PATH%` drops the compiler: use `cmd /v:on` and `!PATH!`, or a `.bat` file;
  - with delayed expansion on, `!` inside a command (e.g. a PowerShell `-c` with `!x`) is eaten: put such code in a
    `.ps1` file run with `-File`;
  - `copy /b <full path> +,,` (the usual "touch") writes a copy into the current folder instead of touching the file,
    and `copy /y` keeps the old time: nmake then rebuilds nothing. Touch with PowerShell
    (`(Get-Item f).LastWriteTime = Get-Date`) and rebuild the tests too after a change of a header such as
    `FileWriter.h` (`TestFileWriterRotationScenarios` subclasses `FileWriter`);
  - the library's multi-line messages (the writer configuration) have bare `\n` inside them: on Windows only the
    message terminators are `\r\n`.
- Windows network share (manual check, after a change of how `FileWriter` opens or writes its file): run the test
  programs from a folder on a share (`pushd \\localhost\C$\<folder>` maps a drive letter to it; `prlctl exec` runs
  as SYSTEM and can use the admin share), and give a logger a UNC path. For a connection drop, log one line every
  100 ms to a file on a temporary share (`net share <name>=<folder> /GRANT:Everyone,FULL`, administrator) while another
  command removes it (`net share <name> /delete /y`, which closes the open files) and creates it again; then check
  that every line is in the file, and remove the share. Seen 2026-12-02: a handle opened with `FILE_APPEND_DATA` only
  is not reconnected (every later write fails with error 59), a handle with ordinary write access is.
- `TestRegressionCoverage` includes `lib/config.pri`: its network and database cases exist only when the same
  switches (`ENABLE_UNQL_NETLOG`, `ENABLE_UNQL_DBLOG`) were used for the library. A mismatch fails at link time or
  silently drops the cases: compare the number of test functions run with the expected one.
- `lib/ut` is built the same way from `lib/ut/unql-ut.pro`. It links `-lUniqLogger` with the platform suffix. On
  macOS its programs have no rpath to the library: run them with `DYLD_LIBRARY_PATH=$UNQL_SRC/lib/last_build`.
  `lib/ut/build` is not git-ignored (`*/build/*` matches one level only): build elsewhere or delete it afterwards.
- Qt 6.8 on Apple Silicon: the test projects do not include `lib/qt_yield_workaround.pri`, so `TestTimeUtilsTicking`
  and the `lib/ut` programs stop with `implicitly declaring library function '__yield'`. Run qmake in the program's
  build folder with `"QMAKE_CXXFLAGS+=-include $UNQL_SRC/lib/src/qt_arm_acle_workaround.h"`. Seen 2026-12-01 with
  Qt 6.8.6. Variables given on the qmake command line of `tests/tests.pro` or `lib/ut/unql-ut.pro` do reach the
  subprojects when the build folder is new (`scripts/coverage.sh` relies on it, checked 2026-12-10 with Qt 6.8.6);
  in a build folder with existing sub-Makefiles they may not (not verified).
- `TestFileWriterRotationScenarios` includes `ext/filecompressor/src/NrFileCompressor.h` relative to `lib/src`: in a
  worktree that uses `depspath.pri` instead of `lib/src/ext`, add `"INCLUDEPATH+=<folder that holds ext>"` to its
  qmake call.

- TLS tests (`TestRegressionCoverage`, Qt >= 6.4, an in-process `QSslServer` with the test-only certificates of the
  test file):
  - On macOS, Secure Transport imports a TLS server's key into the login keychain and asks the user to allow each
    rebuilt binary (a dialog that "Always" does not silence). `initTestCase` sets `QT_SSL_USE_TEMPORARY_KEYCHAIN=1`;
    a new test program or probe with a TLS server needs it too, before the first server starts.
  - macOS accepts a self-signed server certificate only with `extendedKeyUsage=serverAuth` and, when its notBefore is
    after 2019-07-01, a validity of at most 825 days: the test certificates are backdated to 2019.
  - A test TLS server's handshake runs on the test thread: wait with `QTest::qWaitFor` (it processes events), never
    with a blocking call. `flush()` does not wait for the connection: messages flushed before the writer is connected
    stay queued and are sent when it connects. Use `writerFlushSecs = 1` when the test waits for the text.

## 2a. Android emulator and iOS simulator
Build the library for the platform first (skill `uniqlogger-build`, `platforms.md`). No tracked build file is changed
for these runs: everything goes on the qmake command line. Seen working 2026-12-02 with Qt 6.8.6.
- Common qmake arguments for a test program: `-qtconf $QT_ROOT/<kit>/bin/target_qt.conf`, `CONFIG+=release` (the
  library build used), and `-after "QT+=gui sql network"` (a Qt Test app needs `gui` on mobile; `sql` and `network`
  for the database and network switches).
- Android (`-spec android-clang`, AVD arm64, kit `android_arm64_v8a`; `JAVA_HOME` = a JDK 17, `ANDROID_SDK_ROOT`,
  `ANDROID_NDK_ROOT`): `LIBS+=-L<folder with a libUniqLogger.so link to lib/last_build/libUniqLogger_arm64-v8a.so>`,
  `ANDROID_EXTRA_LIBS+=` that library plus `libssl_3.so` and `libcrypto_3.so` of KDAB's android_openssl (TLS tests);
  `make`, `make INSTALL_ROOT=$PWD/android-build install`, then `androiddeployqt --input
  android-<Name>-deployment-settings.json --output $PWD/android-build --android-platform android-<api> --gradle`.
  Install the apk with `adb install -r`, start it with `adb shell am start -n
  org.qtproject.example.<Name>/org.qtproject.qt.android.bindings.QtActivity` (test functions:
  `-e applicationArguments "'<names>'"`), and read the results with `adb logcat -d -s QTestLib:*` until a `Totals:`
  line appears.
- iOS simulator (`-spec macx-ios-clang CONFIG+=iphonesimulator CONFIG+=simulator`, plus
  `QMAKE_APPLE_SIMULATOR_ARCHS=x86_64` and the `__yield` workaround include of section 2): Qt's iOS kit gives an
  x86_64 app, which runs under Rosetta. `make` runs xcodebuild; when it stops with "Build input file cannot be found:
  moc_<file>.cpp", run `make` again. Then `xcrun simctl install <udid> <app>` and `xcrun simctl launch --console
  --terminate-running-process <udid> com.yourcompany.<Name> [functions]`; an underscore in the target name becomes a
  hyphen in the bundle id (`com.yourcompany.ut-syslog`).
- The app's working folder is not writable on iOS: `TestFileWriterRotationScenarios` needs a scratch source added
  with `SOURCES+=` that changes the working folder to `$HOME/Documents` in a static constructor
  (`__attribute__((constructor))`), or most of its tests fail on `mkdir`.
- Clean up: uninstall the apps, shut down the simulator and the emulator you started (`adb emu kill`).

## 3. Reading results
- Every program ends with `Totals: N passed, M failed, K skipped`. Report these lines, not "it passed".
- A program that crashes or hangs prints no `Totals:` line: that is a failure, and a hang usually means a writer
  thread did not stop.
- macOS: every program that links the library dies at start with `Killed: 9` (no output, exit code 137) after the
  library was rebuilt, while `TestTimeUtilsTicking` (which does not link it) still runs. The post-link step copied the
  new library over the old file in `lib/last_build` in place, and the system kept the old signature of that file
  (seen 2026-12-02, Qt 6.8.6, macOS 26). Replace the file with a new one: copy `lib/build/<kit>/debug/bin/<lib>` to
  `lib/last_build/<lib>.new`, then `mv -f` it over `lib/last_build/<lib>`.
- Compare with a baseline: run the same programs on the unchanged branch before you change code, and report both.
- Leftover files from a failed run (log files, `.zip`, `.gz` in the test folder) can fail the next run: delete the
  ones the run created, by explicit path.

## 3a. Sanitizers (skill `cpp-diagnostics`)
- A sanitizer build of the library copies itself into `lib/last_build` like the normal one: build it in a separate
  worktree, or save `lib/last_build` first and put it back afterwards; the test programs load whichever is there.
- Qt is not instrumented. ThreadSanitizer then reports objects handed from one thread to another through Qt's event
  queue (a queued `invokeMethod` functor, a posted event, `deleteLater`) and glibc's internal allocations as races:
  check that the two accesses are linked by such a hand-off before calling a report a bug, and compare with the
  unchanged branch. On macOS a TSan run that reported anything ends with an abort (exit 134) after the `Totals:`
  line; that is not a crash. Dated counts are in `baselines.md`.

## 4. Timing
- `TestMessagesCompression` sleeps one second between ten messages and `TestDummyDelete` sleeps a second after
  deleting a logger; `TestRegressionCoverage` waits with `QTest::qWait(100)` for writers to flush and
  `waitForReadyRead(300)` on a UDP socket in the syslog cases. A slow or loaded machine can fail them: rerun alone
  before calling a failure a regression.
- `TestTimeUtilsTicking` compares against the current time; run it twice around a minute, hour or day boundary if
  it fails once.
- Writers flush on a timer (`writerFlushSecs`, default 5): in a test, call `flush()` or
  `UniqLogger::flushAllWriters()` before reading a file, and set `writerFlushSecs = 1` when the test waits.
- Never fix a flaky test by lengthening a sleep without saying so in the report.

## 5. Writing a test
- Test first: write it, run it on the unchanged code and see it fail for the right reason.
- Use `uniqueName()` style instance names so tests do not share a `UniqLogger` instance (instances are process wide
  and named; `UniqLogger::instance` ignores a different thread count for an existing name).
- Cover: normal use, boundary values of `WriterConfig`, wrong arguments and wrong state with the expected `ok`
  code (`UNQL::ErrorType`), two loggers on the same file (shared writer), logger deleted then recreated (dormant
  writer), a logger used from two threads, and cleanup of files and loggers (`delete logger`, then
  `purgeUnusedWriters()`).
- Public enum values are part of the contract: a test may assert the numeric values of
  `LogMessagePriorityType` and the `WriterConfig` enums.
- New test program: it needs a `.pro` and an entry in `tests/tests.pro` (build file change: ask first).

## 6. Coverage
Line and branch coverage of `lib/src` by `tests` and `lib/ut`, with clang source-based coverage.
- `scripts/coverage.sh <build dir> [program names...]` (from the repository root, bash 3.2 compatible) builds the
  library and the tests with `-fprofile-instr-generate -fcoverage-mapping` (release, the network and database writers
  on: `COV_DEFINES`), runs every test program from its own folder with a timeout (`TEST_TIMEOUT`, default 600 s) and
  writes in `<build dir>`: `summary.txt` (one line per program), `logs/`, `report.txt`, `coverage.json`, `html/` and
  `coverage.txt` (`llvm-cov show` with branch counts). `ext`, moc and qrc files, tests and system headers are
  excluded. A rerun of some programs replaces only their profiles.
- `.github/workflows/coverage.yml` runs it on GitHub (Ubuntu 24.04, Qt 6 from Ubuntu) on every push to master and
  every pull request, with the SonarQube build-wrapper around the library build (`LIB_MAKE_WRAPPER`), then sends the
  analysis with the coverage to SonarQube Cloud (`lib/ci/sonar-project.properties`). No stored secret: secretless
  analysis exchanges the job's GitHub OIDC token for a short-lived project token (`sonarqube-auth-action`, organization
  setting "Enable secretless analysis for GitHub Actions"); pull requests from forks get no OIDC token, so for them
  the tests run and the analysis is skipped. The job fails when a test program did not pass.
- `scripts/fetch_deps.py` clones the dependencies of `lib/deps.json` into `lib/src/ext` (used by the workflows).
- Needs clang plus `llvm-profdata` and `llvm-cov` (Xcode's on macOS), `QMAKE` for a Qt 6, no `lib/config.pri`.
  The library lands in `lib/last_build` of the checkout (hard-coded): use a dedicated checkout or worktree.
- macOS: one architecture (the host's). The script stops when the Mac is not on AC power and keeps it awake with
  `caffeinate` while it runs (a sleeping Mac breaks the timing tests).
