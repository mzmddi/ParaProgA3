# Parallel Floyd (all-pairs shortest paths)

This template holds everything that is *not* the assignment: the build, the
tests, the input graphs, timing and verification, the CSV output, the
OpenMPI hostfile, the SLURM jobs, the plots and the sequential Floyd (the
speedup baseline, not graded). You write the two parallel Floyd functions.
Everything else already works.

```
include/floyd.hpp             the functions' contracts (documented here)
src/sequential_floyd.cpp      GIVEN the baseline for every speedup (Algorithm 10.3)
src/broadcast_floyd.cpp       TODO  Requirement 1: one-to-all broadcasts (Algorithm 10.4)
src/pipelined_floyd.cpp       TODO  Requirement 2: pipelined one-to-one messages (Figure 10.9)
include/common.hpp, src/common.cpp   options, random graphs, verification, host mapping, CSV
apps/*_main.cpp               the programs: graph -> your function -> time -> verify -> CSV
tests/test_sequential.cpp     Google Test unit tests for sequential_floyd
tests/mpi_smoke.sh            runs every program for several p and n, checks ok=1
cluster/run_apini.sh          benchmark sweep on apini (course hostfile, p = 1..8)
speed/run_on_speed.sh         one command for the Speed cluster (tests or benchmark)
CMakeLists.txt                the same build for CMake / CLion (the Makefile stays the default)
scripts/build.sh              builds bin/ with make (default) or CMake (BUILD=cmake)
scripts/get_googletest.sh     downloads Google Test 1.14.0 into third_party/
scripts/plot_speedup.py       speedup plots (Requirement 4)
```

## Quickstart (your machine)

You need an MPI compiler (`mpicxx`) and `mpirun`: on macOS `brew install open-mpi`,
on Ubuntu `sudo apt install libopenmpi-dev openmpi-bin`.

```bash
bash scripts/get_googletest.sh     # once; needs internet
make                               # bin/sequential bin/broadcast bin/pipelined
make test                          # unit tests + MPI smoke test
./bin/sequential --n 1000 --header
mpirun --oversubscribe -np 4 ./bin/broadcast --n 1000 --show-mapping
mpirun --oversubscribe -np 4 ./bin/pipelined --n 1000
```

**`make test` fails until you implement the parallel functions.** That is
expected: the stubs do nothing, so most broadcast and pipelined smoke runs
report failures. (A few pass even with the stubs, such as graphs with 0 or 1
node.) The unit tests and the sequential runs already pass, because
`src/sequential_floyd.cpp` is given: it is the baseline of every speedup and
is not graded. Its loops are a good local computation for your parallel
versions. Work through the TODOs:

1. `src/broadcast_floyd.cpp` (Requirement 1): the whole parallel program after
   the cost matrix exists on rank 0. That means choosing a partition (the
   book's 2-D blocks on a grid of processes, or another one you justify),
   distributing the matrix for any n and p, the n iterations with one-to-all
   broadcasts of row k and column k, and collecting the result on rank 0.
   Make the broadcast rows of `make smoke` pass.
2. `src/pipelined_floyd.cpp` (Requirement 2): the same, but row k and column k
   travel between neighbouring processes with one-to-one messages, and each
   process starts iteration k as soon as its own pieces have arrived.
   Make the pipelined rows of `make smoke` pass.

What the template does *not* do for you: any MPI communication of the
algorithms. The harness only calls MPI_Init/MPI_Finalize, starts and stops the
timer around your function, checks the result on rank 0, and reports which
node each rank runs on.

Every program prints one CSV row: `version,p,nodes,n,seconds,ok`.
`n` is the number of graph nodes (the matrix is n x n). `ok = 1` means every
entry of the result equals that of a separate sequential Floyd-Warshall in
`src/common.cpp` (not your code). The check runs after the timed region, so
each run lasts about one sequential run longer than `seconds` says. `nodes` is
the number of distinct hosts the ranks ran on. The exit code is 1 when
`ok = 0`, so scripts notice failures. Options: `--n`, `--seed`, `--density`,
`--header`, `--show-mapping`, `--help`.

The input is a random directed graph: each edge i -> j exists with
probability `--density` (default 0.1) and costs 1 to 100; no edge is `INF`
(see `include/floyd.hpp`). The run time of Floyd does not depend on the
density, but sparse graphs (e.g. `--density 0.01`) leave many pairs
unreachable, which tests your handling of `INF`.

### CMake and CLion (optional)

`CMakeLists.txt` builds exactly the same programs into the same `bin/`
folder, so every script works whichever tool built them. Use it if you prefer
CMake or want CLion's full support (code navigation, the Google Test runner,
the debugger); keep using `make` if you do not have CMake (apini has none).

* **CLion:** *File > Open* the project folder and accept the CMake project.
  Pick the `Debug` profile to debug (`-O0 -g`) and `Release` for timings
  (`-O2`, like the Makefile). Run configurations `sequential`, `broadcast`,
  `pipelined` and `unit_tests` are created for you; the unit tests also
  appear one by one in the test runner. For an MPI run, use a terminal
  (`mpirun ... ./bin/broadcast`) or set the run configuration's executable to
  `mpirun` with program arguments `--oversubscribe -np 4 $ProjectFileDir$/bin/broadcast --n 20`.
* **Terminal:**
  ```bash
  cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release
  cmake --build build-cmake -j
  ctest --test-dir build-cmake --output-on-failure   # unit tests + MPI smoke test
  ```
  Google Test comes from `third_party/googletest` if you ran
  `scripts/get_googletest.sh`; otherwise CMake downloads it.

Both builds write to `bin/`: the last one you ran wins. A Debug build is
fine for testing, but rebuild in Release (or with `make`) before timing.

Useful while developing:
```bash
make unit                                         # only the Google Test tests
./bin/unit_tests --gtest_filter='*Chain*'         # only some tests
PS="2 4" NS="100" make smoke                      # a quick smoke test
VERSIONS=broadcast make smoke                     # only Requirement 1
```

`VERSIONS` (default `broadcast pipelined`) picks the parallel programs that
every script tests and times: `make smoke`, `cluster/run_apini.sh` and
`speed/run_on_speed.sh` (submit and bench).

## Running on apini (p = 1, 2, 4, 6, 8; at most 10)

apini has no job scheduler: you run `mpirun` yourself with the course hostfile
`/media/pkg/apini-scripts/apini_hostfile` (5 nodes x 2 slots).

1. Build: `make` (`mpicxx` is on the PATH on apini; there is no cmake).
2. Check the mapping (ranks spread over the hosts):
   ```bash
   mpirun -np 4 --map-by node --hostfile /media/pkg/apini-scripts/apini_hostfile \
       --mca btl_tcp_if_include ens18 --mca oob_tcp_if_include ens18 \
       ./bin/broadcast --n 16 --show-mapping
   ```
   `--map-by node` places the ranks round robin, one per node. Without it,
   OpenMPI fills the first node's slots first and several ranks share a
   machine. With 5 nodes, p = 6 and 8 necessarily put two ranks on some nodes;
   say so in your report. The two `--mca` flags keep MPI traffic on the
   network interface that works between apini nodes.
3. Benchmark: `bash cluster/run_apini.sh`. It writes `results/apini_<date>.csv`
   for p in {1, 2, 4, 6, 8}; the sequential runs also go through `mpirun -np 1`,
   so they run on a cluster node and not on the machine you are logged in to.

## Running on Speed (12 and 16 workers)

From a Speed login node, inside your copy of this project:

```bash
bash scripts/get_googletest.sh       # once (compute nodes may have no internet)
bash speed/run_on_speed.sh           # submit the tests, wait, print RESULT: PASS/FAIL
bash speed/run_on_speed.sh bench     # submit the benchmark sweep (Requirements 3 and 4)
```

`run_on_speed.sh` copies the project to `/speed-scratch/$USER/floyd/src`
and submits two jobs:
* a build and test job on one node: unit tests plus an oversubscribed smoke test
  (built with `make`, or with CMake if you set `BUILD=cmake`);
* if that passes, a multi-node job with one rank per node. It checks that every
  run computes the right shortest paths **and** ran on p distinct nodes.

Everything goes to `/speed-scratch/$USER/floyd/`:

| folder | contents |
|---|---|
| `src/` | the staged code (built there) |
| `input/` | the configuration of each submission |
| `output/` | test CSV, `summary.txt`, `*.status`, `bench_<job>.csv`, plots |
| `logs/` | SLURM output and the per-job logs |
| `work/` | hostfiles, job ids |

Sub-commands: `submit`, `status`, `wait`, `report`, `bench`. The last line of
`report` is `RESULT: PASS` (exit 0), `RESULT: FAIL` (exit 1) or
`RESULT: PENDING` (exit 2). Settings go in environment variables:

```bash
NODES=8 bash speed/run_on_speed.sh                    # if you cannot get 16 nodes
BUILD=cmake bash speed/run_on_speed.sh                # build with CMake (module loaded if needed)
MODULES="openmpi/4.1.6" PARTITION=ps bash speed/run_on_speed.sh
PS="1 2 4 8 16" NS="1000 2000 4000" REPS=5 bash speed/run_on_speed.sh bench
```

If you do not use Speed, run up to 10 workers on apini and say so in your
results, as the handout asks.

## Plots (Requirement 4)

```bash
python3 scripts/plot_speedup.py results/apini_<date>.csv --out results/plots
```
This writes `summary.csv` (T_p, T_seq, speedup, efficiency) and three PNGs:
speedup vs. workers (one line per n), speedup vs. graph size (one line per
p), and `broadcast_vs_pipelined.png`, the ratio of the two run times (above 1:
the pipelined version is faster). The PNGs need matplotlib:
`pip install --user matplotlib`.

## Common pitfalls

* **`mpicxx: command not found` on a cluster.** Run `module load` with an
  OpenMPI module first (`module avail openmpi`). Batch jobs do not inherit
  your interactive modules; the scripts in `speed/` load one for you.
* **`Illegal instruction` on some nodes.** You built with `-march=native` on
  one CPU model and ran on another. `ARCH` is empty by default; keep it empty
  on clusters with mixed node types.
* **All ranks on one node.** OpenMPI fills a node's slots first unless you
  pass `--map-by node` (apini) or use a `slots=1` hostfile (the Speed jobs).
  Check the `nodes` column or `--show-mapping`.
* **"There are not enough slots available".** On your laptop, add
  `--oversubscribe` (`make test` already does). On apini, it means you asked
  for more ranks than the hostfile has slots (10).
* **`--bind-to core` errors on macOS.** Use `--bind-to none` locally.
* **macOS ships bash 3.2.** The scripts avoid bash 4 features (`mapfile`,
  associative arrays). Keep it that way if you edit them.
* **Google Test not found.** Run `bash scripts/get_googletest.sh` once. It is
  not committed, and compute nodes usually cannot download it.
* **Negative distances.** `INF + INF` fits in an int only because `INF` is
  half of `INT_MAX`. Do not replace it with `INT_MAX`, and do not add a cost to
  a value that may already be larger than `INF`.
* **Timing.** The timed region is "cost matrix on rank 0" to "shortest paths
  on rank 0" (distribution, the n iterations, collection). The work grows like
  n^3, so pick sizes where the sequential run takes from a fraction of a second
  to about a minute. Laptop timings with `--oversubscribe` are not results;
  benchmark on the clusters.
* **p = 2, 6, 8, 12.** The book's 2-D block mapping assumes a sqrt(p) x sqrt(p)
  grid of processes. Your functions are called with every rank, for every p,
  so decide what shape you use when p is not a square (and when n < p), and
  explain the choice in the report.
* **Deadlocks in the pipelined version.** Neighbours can be in different
  iterations. Two processes that both call a blocking `MPI_Send` to each other
  (or a chain of them) can wait forever once messages are large. Think about
  who sends, who receives, and in what order, before you run on the cluster.
