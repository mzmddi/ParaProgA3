// bin/pipelined -- Requirement 2 (pipelined one-to-one messages): runs pipelined_floyd.
//   mpirun -np P ./bin/pipelined --n 1000 --seed 1 [--density 0.1] [--header] [--show-mapping]
// Prints on rank 0: version,p,nodes,n,seconds,ok   (exit code 1 if wrong)
// Timed region: "cost matrix on rank 0" -> "shortest paths on rank 0", so it
// includes distributing and collecting the matrix. If you report something
// else, say so in your write-up.
#include "common.hpp"
#include "floyd.hpp"

#include <mpi.h>

int main(int argc, char **argv)
{
    MPI_Init(&argc, &argv);
    const Options o = parse_options(argc, argv);
    int rank, p;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &p);
    const int nodes = count_distinct_hosts(MPI_COMM_WORLD, o.show_mapping);

    std::vector<int> costs, d;
    if (rank == 0)
    {
        costs = random_graph(o.n, o.density, o.seed);
        d = costs;
    }

    MPI_Barrier(MPI_COMM_WORLD);
    const double t0 = MPI_Wtime();
    pipelined_floyd(d, o.n, MPI_COMM_WORLD);
    const double seconds = MPI_Wtime() - t0;

    int exit_code = 0;
    if (rank == 0)
    {
        const bool ok = check_shortest_paths(costs, d, o.n);
        if (o.header)
            print_csv_header();
        print_csv_row("pipelined", p, nodes, o.n, seconds, ok);
        exit_code = ok ? 0 : 1;
    }
    MPI_Finalize();
    return exit_code;
}
