#!/usr/bin/env bash
# MPI smoke test: runs every program for several process counts and graph
# sizes and checks that each run prints ok=1 and exits with 0. Correctness only.
#
#   bash tests/mpi_smoke.sh                     # on your machine (oversubscribed)
#   PS="1 2 4" NS="100" bash tests/mpi_smoke.sh
#   MPIRUN="mpirun --map-by node --hostfile /media/pkg/apini-scripts/apini_hostfile" MPIFLAGS= \
#       PS="1 2 4 6 8 10" bash tests/mpi_smoke.sh   # on apini, one rank per node
#   VERSIONS=broadcast bash tests/mpi_smoke.sh      # only one version
set -u
cd "$(dirname "$0")/.."
MPIRUN=${MPIRUN:-mpirun}
MPIFLAGS=${MPIFLAGS---oversubscribe}
PS=${PS:-"1 2 3 4 6 8"}
# n < p (some processes own nothing), n not a multiple of the grid, larger n.
NS=${NS:-"0 1 5 64 101 300"}
DENSITIES=${DENSITIES:-"0.03 0.3"}
VERSIONS=${VERSIONS:-"broadcast pipelined"}
fail=0 runs=0

check() {  # check <description> <command...>
    local desc=$1 out rc ok try
    shift
    for try in 1 2 3; do   # retry only when mpirun itself failed to start (seen on macOS)
        out=$("$@" 2>&1); rc=$?
        echo "$out" | grep -q "PMIx server's listener thread failed" || break
    done
    ok=$(echo "$out" | grep -E '^(sequential|broadcast|pipelined),' | tail -1 | awk -F, '{print $NF}')
    runs=$((runs + 1))
    if [ $rc -eq 0 ] && [ "$ok" = "1" ]; then
        echo "ok   $desc"
    else
        echo "FAIL $desc (exit $rc, ok=${ok:-none})"
        echo "$out" | tail -3 | sed 's/^/       /'
        fail=$((fail + 1))
    fi
}

for N in $NS; do
    check "sequential n=$N" ./bin/sequential --n "$N" --density 0.1
done
for P in $PS; do
    for N in $NS; do
        for D in $DENSITIES; do
            for prog in $VERSIONS; do
                # shellcheck disable=SC2086
                check "$prog p=$P n=$N density=$D" $MPIRUN $MPIFLAGS -np "$P" "./bin/$prog" --n "$N" --density "$D" --seed 7
            done
        done
    done
done

if [ $fail -ne 0 ]; then
    echo "mpi_smoke: $fail of $runs runs FAILED"
    exit 1
fi
echo "mpi_smoke: all $runs runs passed"
