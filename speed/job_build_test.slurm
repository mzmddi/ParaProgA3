#!/bin/bash
# Job 1 of 2: build on one compute node and run the unit tests and the
# single-node (oversubscribed) MPI smoke test. Submitted by run_on_speed.sh.
#SBATCH --job-name=floyd_build_test
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=8
#SBATCH --mem=8G
#SBATCH --time=00:30:00

set -uo pipefail
. "$SRC/speed/env.sh"
NAME=build_test
LOG=$LOGS/${NAME}_${SLURM_JOB_ID}.log
exec > >(tee -a "$LOG") 2>&1
echo "== $NAME on $(hostname) at $(date)"

fail() { echo "FAIL: $1"; qs_status "$NAME" FAIL "$1"; exit 1; }

qs_load_mpi || fail "no OpenMPI toolchain (set MODULES; see $LOG)"
mpicxx --version | head -1
cd "$SRC" || fail "missing $SRC"
[ -f third_party/googletest/googletest/src/gtest-all.cc ] \
    || fail "Google Test missing: run 'bash scripts/get_googletest.sh' on the login node"

qs_load_cmake || fail "BUILD=cmake but no cmake (module avail cmake), or use BUILD=make"
echo "build tool: ${BUILD:-make}"
bash scripts/build.sh --clean --tests                       || fail "build failed (${BUILD:-make})"
./bin/unit_tests                                            || fail "unit tests failed"
MPIFLAGS="--oversubscribe --bind-to none" bash tests/mpi_smoke.sh || fail "single-node MPI smoke test failed"

qs_status "$NAME" PASS "build (${BUILD:-make}) + unit tests + single-node MPI smoke test"
echo "PASS: $NAME"
