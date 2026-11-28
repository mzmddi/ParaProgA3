#!/usr/bin/env bash
# Builds the programs into bin/ with make (default) or CMake. Used by
# cluster/run_apini.sh and the Speed jobs; also handy by hand.
#
#   bash scripts/build.sh                 # make: bin/sequential bin/broadcast bin/pipelined
#   bash scripts/build.sh --tests         # ... and bin/unit_tests (needs Google Test)
#   BUILD=cmake bash scripts/build.sh     # the same through CMake (build dir: build-cmake/)
#   bash scripts/build.sh --clean         # start from scratch
#
# Settings: BUILD (make | cmake), ARCH (extra CPU flags; keep empty on
# clusters), JOBS (parallel compile jobs, default 4).
# apini has no cmake: keep the default there. On Speed, BUILD=cmake loads a
# cmake module if needed (speed/env.sh).
set -euo pipefail
cd "$(dirname "$0")/.."
BUILD=${BUILD:-make}
ARCH=${ARCH:-}
JOBS=${JOBS:-4}
tests=0 clean=0
for a in "$@"; do
    case $a in
        --tests) tests=1 ;;
        --clean) clean=1 ;;
        *) echo "usage: [BUILD=make|cmake] $0 [--tests] [--clean]" >&2; exit 64 ;;
    esac
done

case $BUILD in
    make)
        [ $clean -eq 1 ] && make clean >/dev/null
        make -j"$JOBS" ARCH="$ARCH"
        [ $tests -eq 0 ] || make -j"$JOBS" ARCH="$ARCH" bin/unit_tests
        ;;
    cmake)
        command -v cmake >/dev/null 2>&1 || { echo "error: cmake not found (use BUILD=make)" >&2; exit 1; }
        [ $clean -eq 1 ] && rm -rf build-cmake bin
        cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release -DARCH="$ARCH"
        targets="sequential broadcast pipelined"
        [ $tests -eq 0 ] || targets="$targets unit_tests"
        # shellcheck disable=SC2086
        cmake --build build-cmake -j "$JOBS" --target $targets
        ;;
    *) echo "error: BUILD must be make or cmake (got '$BUILD')" >&2; exit 64 ;;
esac
echo "build ($BUILD): $(ls bin | tr '\n' ' ')"
