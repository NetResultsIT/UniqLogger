#!/bin/bash
# Nightly coverage of master for SonarQube: runs scripts/coverage.sh, then sends one analysis of that build, with its
# coverage, to the SonarQube project uniqlogger.
#
# usage (from the repository root): scripts/coverage_sonar.sh <build dir>
#
# The checkout must be prepared as for a normal build: the dependencies in lib/src/ext (or a lib/depspath.pri), and no
# lib/config.pri. Run it on a checkout used only for this, since coverage.sh writes the library into lib/last_build.
#
# Needs on the machine: Qt 6 (QMAKE), clang and the llvm tools (llvm-profdata, llvm-cov), the SonarQube
# build-wrapper and sonar-scanner, python3 (to read the coverage percentage).
#
# Environment:
#   SONAR_TOKEN       required; read by sonar-scanner itself, so it is not on a command line or in the log
#   SONAR_HOST_URL    required (the URL of the SonarQube server; none is written in this public repository)
#   SONAR_BRANCH      optional; when empty, no branch name is passed and the analysis goes to the main branch of the
#                     project (nothing else analyses this project)
#   SONAR_SCANNER     default sonar-scanner
#   BUILD_WRAPPER     default build-wrapper-linux-x86-64
#   and those of coverage.sh (QMAKE, JOBS, TEST_TIMEOUT, COV_DEFINES)
#
# Exit code: 0 when the analysis was sent and every test program passed; 1 when it was sent but a program failed,
# crashed or was not built (its coverage still counts: the code it ran was run); 2 when nothing was sent.

set -u

BUILD=${1:-}
[ -n "$BUILD" ] || { echo "usage: $0 <build dir>"; exit 2; }
[ -f lib/uniqlogger.pro ] && [ -f scripts/coverage.sh ] || { echo "run it from the repository root"; exit 2; }
[ -n "${SONAR_TOKEN:-}" ] || { echo "SONAR_TOKEN is not set"; exit 2; }
[ -n "${SONAR_HOST_URL:-}" ] || { echo "SONAR_HOST_URL is not set"; exit 2; }
ROOT=$(pwd)
SONAR_BRANCH=${SONAR_BRANCH:-}
SONAR_SCANNER=${SONAR_SCANNER:-sonar-scanner}
BUILD_WRAPPER=${BUILD_WRAPPER:-build-wrapper-linux-x86-64}
JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN)}

# what this machine has, in the log
echo "== tools"
for tool in clang llvm-profdata llvm-cov "$BUILD_WRAPPER" "$SONAR_SCANNER"; do
    echo "$tool: $(command -v "$tool" || echo 'NOT FOUND')"
done
clang --version 2>/dev/null | head -1
for tool in "$SONAR_SCANNER" "$BUILD_WRAPPER" clang; do
    command -v "$tool" > /dev/null || { echo "not found: $tool"; exit 2; }
done

mkdir -p "$BUILD" || exit 2
BUILD=$(cd "$BUILD" && pwd)
BW_OUT=$BUILD/sonar_outputs
# a full run every night: no profile, log or compile command of an older build may survive; the library is rebuilt
# from scratch, since the build-wrapper records only the files compiled while it runs
rm -rf "$BUILD/lib" "$BUILD/ut" "$BUILD/tests" "$BUILD/profiles" "$BUILD/logs" "$BUILD/html" "$BW_OUT" \
    "$BUILD/summary.txt" "$BUILD/coverage.txt" "$BUILD/coverage.json"

LIB_MAKE_WRAPPER="$BUILD_WRAPPER --out-dir $BW_OUT" scripts/coverage.sh "$BUILD"
covrc=$?
[ -s "$BUILD/coverage.txt" ] || { echo "coverage.sh (exit $covrc) wrote no coverage.txt: nothing sent"; exit 2; }
[ -s "$BW_OUT/compile_commands.json" ] || { echo "no compile_commands.json in $BW_OUT: nothing sent"; exit 2; }

# a program passed when it exited with 0; coverage.sh writes "<name> rc=<code> ..." or "<name> NOT BUILT"
BAD=$(grep -v -E '^[^ ]+ rc=0( |$)' "$BUILD/summary.txt")

VERSION=$(sed -n 's/^VERSION *= *//p' lib/uniqlogger.pro | head -1 | tr -d ' \r')
BRANCHARG=()
[ -z "$SONAR_BRANCH" ] || BRANCHARG=("-Dsonar.branch.name=$SONAR_BRANCH")
(cd lib && "$SONAR_SCANNER" \
    -Dsonar.projectBaseDir="$ROOT/lib" \
    -Dproject.settings="$ROOT/lib/ci/sonar-project.properties" \
    -Dsonar.host.url="$SONAR_HOST_URL" \
    ${BRANCHARG[@]+"${BRANCHARG[@]}"} \
    -Dsonar.projectVersion="$VERSION" \
    -Dsonar.cfamily.compile-commands="$BW_OUT/compile_commands.json" \
    -Dsonar.cfamily.llvm-cov.reportPath="$BUILD/coverage.txt" \
    -Dsonar.cfamily.threads="$JOBS")
scanrc=$?
[ $scanrc = 0 ] || { echo "sonar-scanner failed (exit $scanrc)"; exit 2; }

# for TeamCity: the line coverage as a statistic, and a build problem when a test program did not pass
lines=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["data"][0]["totals"]["lines"]["percent"])' \
    "$BUILD/coverage.json" 2>/dev/null)
[ -n "$lines" ] && echo "##teamcity[buildStatisticValue key='CodeCoverageL' value='$lines']"
if [ -n "$BAD" ]; then
    echo "test programs that did not pass (their coverage was sent anyway):"
    echo "$BAD"
    echo "##teamcity[buildProblem description='UniqLogger: $(echo "$BAD" | wc -l | tr -d ' ') test programs did not pass' identity='uniqlogger_coverage_tests']"
    exit 1
fi
exit 0
