#!/bin/bash
# Code coverage of lib/src by the tests of tests/ and lib/ut, with clang source-based coverage.
#
# usage (from the repository root): scripts/coverage.sh <build dir> [test program names...]
#
# What it does:
#   1. builds the library (release) and the tests with -fprofile-instr-generate -fcoverage-mapping,
#      with the optional writers switched on (COV_DEFINES)
#   2. runs the test programs (all, or the given ones, e.g. TestLogPause ut_wconfig) and collects the profiles
#   3. merges the profiles and writes report.txt, coverage.json (summary), html/ and coverage.txt into <build dir>
#      (coverage.txt: `llvm-cov show` text with branch counts, for sonar.cfamily.llvm-cov.reportPath; it names
#      the sources by their absolute path, so the SonarQube analysis must run on this same checkout)
#
# Profiles are kept per program (profiles/<name>-*.profraw): a run of some programs replaces only their
# profiles, so a full run followed by a rerun of one program gives the coverage of the whole suite.
# Profiles older than the library just built are deleted, since they no longer match its code.
#
# WARNING: the library is copied into lib/last_build of THIS checkout (DSTDIR is hard-coded in
# lib/uniqlogger.pro), and the objects also go to lib/release, so use a dedicated checkout or worktree, not one
# where you also build the normal library. The checkout needs its dependencies in lib/src/ext (or in a
# depspath.pri), and must not have a lib/config.pri: it would be included too and change what is built.
# Needs clang: Xcode on macOS, or clang plus the llvm tools (llvm-profdata, llvm-cov) on Linux.
#
# Environment: QMAKE (default: qmake in PATH, else ~/Qt/6.8.6/macos/bin/qmake), JOBS (default: number of cpus),
# TEST_TIMEOUT (seconds per test program, default 600), COV_DEFINES (qmake DEFINES of the build, default
# "ENABLE_UNQL_NETLOG ENABLE_UNQL_DBLOG": the network and database writers), LIB_MAKE_WRAPPER (a command put
# before the make of the library only, e.g. the SonarQube build-wrapper with its --out-dir: wrapping the tests
# build too would overwrite the compile_commands.json of the library).
# Exit code: 0 report written (see summary.txt for the test results), 1 build or report failed, 2 not run.

set -u

BUILD=${1:-}
[ -n "$BUILD" ] || { echo "usage: $0 <build dir> [test program names...]"; exit 2; }
shift
[ -f lib/uniqlogger.pro ] && [ -f tests/tests.pro ] || { echo "run it from the repository root"; exit 2; }
[ ! -e lib/config.pri ] || { echo "lib/config.pri exists: it would change the build, use a checkout without it"; exit 2; }
mkdir -p "$BUILD" || exit 2
BUILD=$(cd "$BUILD" && pwd)
ROOT=$(pwd)
QMAKE=${QMAKE:-$(command -v qmake || echo "$HOME/Qt/6.8.6/macos/bin/qmake")}
JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN)}
TEST_TIMEOUT=${TEST_TIMEOUT:-600}
COV_DEFINES=${COV_DEFINES-ENABLE_UNQL_NETLOG ENABLE_UNQL_DBLOG}
[ ! -e lib/depspath.pri ] || echo "note: lib/depspath.pri is included by the build"

OS=$(uname -s)
LIBPATHVAR=LD_LIBRARY_PATH
if [ "$OS" = Darwin ]; then
    LIBPATHVAR=DYLD_LIBRARY_PATH; DLLNAME=libUniqLogger.dylib
    # lib/uniqlogger.pro sets x86_64, or arm64 and x86_64 on Apple Silicon: one architecture, so that
    # llvm-cov needs no -arch and the tests (built for the host) load the library
    ARCH=$(uname -m)
    PROFDATA="xcrun llvm-profdata"; COV="xcrun llvm-cov"
    COVARCH="-arch $ARCH"
else
    DLLNAME=libUniqLogger.so; ARCH=""; COVARCH=""
    PROFDATA=$(command -v llvm-profdata || ls -d /usr/lib/llvm-*/bin/llvm-profdata /usr/bin/llvm-profdata-* 2>/dev/null | sort -V | tail -1)
    COV=$(command -v llvm-cov || ls -d /usr/lib/llvm-*/bin/llvm-cov /usr/bin/llvm-cov-* 2>/dev/null | sort -V | tail -1)
    [ -n "$PROFDATA" ] && [ -n "$COV" ] || { echo "llvm-profdata or llvm-cov not found"; exit 2; }
fi

COVFLAGS="-fprofile-instr-generate -fcoverage-mapping"

# qmake_cov <project file> [more qmake arguments]
qmake_cov() {
    local proj=$1; shift
    local spec=() after=()
    # on Linux qmake must use clang, otherwise the flags above are not understood
    [ "$OS" = Linux ] && spec=(-spec linux-clang)
    # after the project file is read, since the project sets the architectures itself
    [ -z "$ARCH" ] || after=(-after "QMAKE_APPLE_DEVICE_ARCHS=$ARCH")
    "$QMAKE" ${spec[@]+"${spec[@]}"} "$proj" CONFIG+=release "DEFINES+=$COV_DEFINES" \
        "QMAKE_CXXFLAGS+=$COVFLAGS" "QMAKE_CFLAGS+=$COVFLAGS" "QMAKE_LFLAGS+=-fprofile-instr-generate" \
        "$@" ${after[@]+"${after[@]}"}
}

# ---- a sleeping Mac breaks the tests that wait for time: on battery, closing the lid puts it to sleep; on AC power
# caffeinate keeps it awake until this script ends (a closed lid with an external display is fine)
if [ "$OS" = Darwin ]; then
    pmset -g batt | grep -q "AC Power" || { echo "STOP: not on AC power"; exit 2; }
    caffeinate -s -w $$ &
fi

echo "== building the library in $BUILD/lib"
mkdir -p "$BUILD/lib" && cd "$BUILD/lib" || exit 1
qmake_cov "$ROOT/lib/uniqlogger.pro" > "$BUILD/build-lib.log" 2>&1 \
    && ${LIB_MAKE_WRAPPER:-} make -j"$JOBS" >> "$BUILD/build-lib.log" 2>&1 \
    || { echo "library build failed, see $BUILD/build-lib.log"; exit 1; }

# the tests link -lUniqLogger; tests_common.pri gives the library folder and an rpath only on macOS
TESTARGS=("LIBS+=-L$ROOT/lib/last_build")
# Qt 6.8 on Apple Silicon: QtCore's qyieldcpu.h needs the workaround that lib/qt_yield_workaround.pri gives the
# library; the test projects do not include it (TestTimeUtilsTicking and lib/ut stop with an error on __yield)
[ "$ARCH" = arm64 ] && TESTARGS+=("QMAKE_CXXFLAGS+=-include $ROOT/lib/src/qt_arm_acle_workaround.h")

echo "== building lib/ut in $BUILD/ut and tests in $BUILD/tests"
mkdir -p "$BUILD/ut" && cd "$BUILD/ut" || exit 1
qmake_cov "$ROOT/lib/ut/unql-ut.pro" "${TESTARGS[@]}" > "$BUILD/build-ut.log" 2>&1
make -k -j"$JOBS" >> "$BUILD/build-ut.log" 2>&1 || echo "make -k reported errors (see $BUILD/build-ut.log)"
mkdir -p "$BUILD/tests" && cd "$BUILD/tests" || exit 1
qmake_cov "$ROOT/tests/tests.pro" "${TESTARGS[@]}" > "$BUILD/build-tests.log" 2>&1
make -k -j"$JOBS" >> "$BUILD/build-tests.log" 2>&1 || echo "make -k reported errors (see $BUILD/build-tests.log)"
cd "$ROOT"

# test programs, by folder: lib/ut/ut_* in $BUILD/ut and tests/Test* in $BUILD/tests;
# a folder qmake put in SUBDIRS has a Makefile; one without executable failed to build
if [ $# -gt 0 ]; then NAMES="$*"
else NAMES="$(cd lib/ut && ls -d ut_*/ | tr -d /) $(cd tests && ls -d Test*/ | tr -d /)"; fi
EXES=""; FAILED=""
for t in $NAMES; do
    case "$t" in ut_*) group=ut ;; *) group=tests ;; esac
    [ -f "$BUILD/$group/$t/Makefile" ] || { echo "skipped (not in SUBDIRS for this configuration): $t"; continue; }
    exe=$(find "$BUILD/$group/$t" -maxdepth 3 -type f -perm -u+x -name "$t" 2>/dev/null | head -1)
    if [ -n "$exe" ]; then EXES="$EXES $exe"; else FAILED="$FAILED $t"; fi
done
[ -z "$FAILED" ] || echo "NOT BUILT (compile or link failed):$FAILED"

# ---- run
LIBS="$ROOT/lib/last_build"
DLL="$ROOT/lib/last_build/$DLLNAME"
[ -e "$DLL" ] || { echo "$DLLNAME not found in lib/last_build"; exit 1; }
mkdir -p "$BUILD/logs" "$BUILD/profiles"
touch "$BUILD/summary.txt"
find "$BUILD/profiles" -name '*.profraw' ! -newer "$DLL" -delete   # from an older library
for exe in $EXES; do
    name=$(basename "$exe")
    rm -f "$BUILD/profiles/$name"-*.profraw
    grep -v "^$name " "$BUILD/summary.txt" > "$BUILD/summary.tmp"; mv "$BUILD/summary.tmp" "$BUILD/summary.txt"
    # the programs write their files in the current folder: each runs in its own folder of the build tree
    ( cd "$(dirname "$exe")" && exec env QT_QPA_PLATFORM=offscreen "$LIBPATHVAR=$LIBS" \
        LLVM_PROFILE_FILE="$BUILD/profiles/$name-%p-%m.profraw" "./$name" > "$BUILD/logs/$name.log" 2>&1 ) &
    pid=$!
    ( sleep "$TEST_TIMEOUT"; kill -9 $pid 2>/dev/null ) > /dev/null 2>&1 &   # no timeout(1) on macOS
    wd=$!
    wait $pid; rc=$?
    pkill -P $wd 2>/dev/null; kill $wd 2>/dev/null; wait $wd 2>/dev/null
    echo "$name rc=$rc $(grep -h '^Totals:' "$BUILD/logs/$name.log" | tail -1)" | tee -a "$BUILD/summary.txt"
done
for t in $FAILED; do echo "$t NOT BUILT" | tee -a "$BUILD/summary.txt"; done

# ---- report, from the profiles of every program run with this library
ls "$BUILD"/profiles/*.profraw >/dev/null 2>&1 || { echo "no profiles were written"; exit 1; }
$PROFDATA merge -sparse "$BUILD"/profiles/*.profraw -o "$BUILD/uniqlogger.profdata" || exit 1

# llvm-cov warns that some functions have mismatched data: some test programs compile library sources into
# themselves (TestFileWriterRotationScenarios, TestTimeUtilsTicking, ...), so their profiles hold the same function
# names with other hashes. Checked 2026-12-10: adding the test programs with -object leaves the coverage of every
# library file unchanged, so the report reads the library alone.
# only the library's own sources (lib/src, not lib/src/ext): the report lists no test, moc or qrc file,
# no dependency, and no Qt or system header that appears through inlined code
SRCS=$(ls "$ROOT"/lib/src/*.cpp "$ROOT"/lib/src/*.h)
IGNORE='(/lib/src/ext[^/]*/|/moc_[^/]*|/qrc_[^/]*|\.moc$|/tests/|/lib/ut/)'
# $SRCS and $COV are split on purpose (no space in the paths of the library's sources is assumed)
$COV report "$DLL" $COVARCH -instr-profile="$BUILD/uniqlogger.profdata" -ignore-filename-regex="$IGNORE" $SRCS > "$BUILD/report.txt"
$COV export "$DLL" $COVARCH -instr-profile="$BUILD/uniqlogger.profdata" -summary-only -ignore-filename-regex="$IGNORE" $SRCS > "$BUILD/coverage.json"
rm -rf "$BUILD/html"
$COV show "$DLL" $COVARCH -instr-profile="$BUILD/uniqlogger.profdata" -format=html -output-dir="$BUILD/html" -ignore-filename-regex="$IGNORE" $SRCS > /dev/null
# for SonarQube (sonar.cfamily.llvm-cov.reportPath): the default text format of llvm-cov show, with branch counts
$COV show "$DLL" $COVARCH -instr-profile="$BUILD/uniqlogger.profdata" --show-branches=count -ignore-filename-regex="$IGNORE" $SRCS > "$BUILD/coverage.txt"
echo "== report: $BUILD/report.txt, $BUILD/coverage.json, $BUILD/html/index.html, $BUILD/coverage.txt (SonarQube)"
head -1 "$BUILD/report.txt"
grep '^TOTAL' "$BUILD/report.txt"
exit 0
