// common.hpp -- the "boring parts", already done for you: command-line
// options, the input graph, verification, host mapping and CSV output.
// You should not need to change this file.
#pragma once

#include <mpi.h>

#include <string>
#include <vector>

struct Options
{
    int n = 1000;              // --n <count>      number of graph nodes
    unsigned seed = 1;         // --seed <s>       graph generator seed
    double density = 0.1;      // --density <x>    probability of each edge i -> j
    bool header = false;       // --header         print the CSV header first
    bool show_mapping = false; // --show-mapping   print "rank r on host" to stderr
};

// Parses the options above. Prints usage and exits on --help or bad input.
Options parse_options(int argc, char **argv);

// The cost matrix c of a random directed graph with n nodes, row-major:
// c[i * n + j] is the cost of edge i -> j, an int in [1, 100]; INF (floyd.hpp)
// if there is no edge; 0 on the diagonal. Each edge exists with probability
// `density`. The same (n, seed, density) gives the same graph on every machine,
// so all versions solve exactly the same problem.
std::vector<int> random_graph(int n, double density, unsigned seed);

// True if d is the all-pairs shortest-path matrix of c: compares every entry
// with a separate sequential Floyd-Warshall in common.cpp (not your code).
// It costs about one sequential run, after the timed region.
bool check_shortest_paths(const std::vector<int> &c, const std::vector<int> &d, int n);

// Number of distinct host names among the processes of `comm` (collective;
// the result is valid on rank 0). With print = true, rank 0 also prints the
// rank -> host mapping to stderr.
int count_distinct_hosts(MPI_Comm comm, bool print);

// One CSV row on stdout:  version,p,nodes,n,seconds,ok
void print_csv_header();
void print_csv_row(const std::string &version, int p, int nodes, int n, double seconds, bool ok);

/*
--- Code I added myself ---
*/
struct gridshape
{
    int r, c;
};
// because i designed two ways to create a grid, i need a simple struct to hold the shape outside of the way the shape is made
// so for example if i do a perfect square portion, r = c
// but if i choose to keep all processes, maybe r != c (example with prime number processes like 7 it'll be just column blocks)

gridshape get_gridshape(int p);

int get_owner(const std::vector<int> &s, int k);

std::vector<int> split_points(int n, int parts);