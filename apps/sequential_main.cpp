// bin/sequential -- the baseline: times sequential_floyd on one node.
//   ./bin/sequential --n 1000 --seed 1 [--density 0.1] [--header]
// Prints: version,p,nodes,n,seconds,ok   (exit code 1 if the output is wrong)
#include "common.hpp"
#include "floyd.hpp"

#include <chrono>

int main(int argc, char** argv) {
    const Options o = parse_options(argc, argv);
    const std::vector<int> costs = random_graph(o.n, o.density, o.seed);
    std::vector<int> d = costs;

    const auto t0 = std::chrono::steady_clock::now();
    sequential_floyd(d, o.n);
    const auto t1 = std::chrono::steady_clock::now();

    const bool ok = check_shortest_paths(costs, d, o.n);
    if (o.header) print_csv_header();
    print_csv_row("sequential", 1, 1, o.n, std::chrono::duration<double>(t1 - t0).count(), ok);
    return ok ? 0 : 1;
}
