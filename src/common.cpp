#include "common.hpp"

#include "floyd.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>

namespace
{

    [[noreturn]] void usage(const char *prog, int code)
    {
        std::fprintf(stderr,
                     "usage: %s [--n COUNT] [--seed S] [--density X] [--header] [--show-mapping]\n"
                     "  --n COUNT       number of graph nodes (default 1000)\n"
                     "  --seed S        graph generator seed (default 1)\n"
                     "  --density X     probability of each edge, 0..1 (default 0.1)\n"
                     "  --header        print the CSV header before the result row\n"
                     "  --show-mapping  print which host every rank runs on (stderr)\n",
                     prog);
        std::exit(code);
    }

    // The reference answer: a plain sequential Floyd-Warshall, written
    // independently of the code under test. Both operands are tested against INF,
    // so it stays correct with negative edge costs (without negative cycles),
    // where Dijkstra's algorithm would not.
    std::vector<int> reference_floyd(std::vector<int> d, int n)
    {
        for (int k = 0; k < n; ++k)
            for (int i = 0; i < n; ++i)
            {
                const int dik = d[static_cast<std::size_t>(i) * n + k];
                if (dik >= INF)
                    continue;
                for (int j = 0; j < n; ++j)
                {
                    const int dkj = d[static_cast<std::size_t>(k) * n + j];
                    int &dij = d[static_cast<std::size_t>(i) * n + j];
                    if (dkj < INF && dik + dkj < dij)
                        dij = dik + dkj;
                }
            }
        return d;
    }

} // namespace

Options parse_options(int argc, char **argv)
{
    Options o;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto value = [&]() -> const char *
        {
            if (i + 1 >= argc)
                usage(argv[0], 2);
            return argv[++i];
        };
        if (a == "--n")
        {
            char *end = nullptr;
            const long n = std::strtol(value(), &end, 10);
            if (*end != '\0' || n < 0 || n > 46340)
                usage(argv[0], 2); // n * n must fit in an int
            o.n = static_cast<int>(n);
        }
        else if (a == "--seed")
        {
            o.seed = static_cast<unsigned>(std::strtoul(value(), nullptr, 10));
        }
        else if (a == "--density")
        {
            char *end = nullptr;
            o.density = std::strtod(value(), &end);
            if (*end != '\0' || o.density < 0 || o.density > 1)
                usage(argv[0], 2);
        }
        else if (a == "--header")
        {
            o.header = true;
        }
        else if (a == "--show-mapping")
        {
            o.show_mapping = true;
        }
        else if (a == "--help" || a == "-h")
        {
            usage(argv[0], 0);
        }
        else
        {
            std::fprintf(stderr, "unknown option: %s\n", a.c_str());
            usage(argv[0], 2);
        }
    }
    return o;
}

std::vector<int> random_graph(int n, double density, unsigned seed)
{
    std::mt19937 gen(seed);
    std::uniform_real_distribution<double> coin(0.0, 1.0);
    std::uniform_int_distribution<int> cost(1, 100);
    std::vector<int> c(static_cast<std::size_t>(n) * n, INF);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
        {
            const bool edge = coin(gen) < density;
            const int w = cost(gen);
            if (i == j)
                c[static_cast<std::size_t>(i) * n + j] = 0;
            else if (edge)
                c[static_cast<std::size_t>(i) * n + j] = w;
        }
    return c;
}

bool check_shortest_paths(const std::vector<int> &c, const std::vector<int> &d, int n)
{
    return d.size() == c.size() && d == reference_floyd(c, n);
}

int count_distinct_hosts(MPI_Comm comm, bool print)
{
    int rank, p, len;
    MPI_Comm_rank(comm, &rank);
    MPI_Comm_size(comm, &p);
    char name[MPI_MAX_PROCESSOR_NAME] = {};
    MPI_Get_processor_name(name, &len);
    std::vector<char> all(rank == 0 ? static_cast<std::size_t>(p) * MPI_MAX_PROCESSOR_NAME : 0);
    MPI_Gather(name, MPI_MAX_PROCESSOR_NAME, MPI_CHAR, all.data(), MPI_MAX_PROCESSOR_NAME,
               MPI_CHAR, 0, comm);
    if (rank != 0)
        return 0;
    std::set<std::string> hosts;
    for (int r = 0; r < p; ++r)
    {
        const std::string h(&all[static_cast<std::size_t>(r) * MPI_MAX_PROCESSOR_NAME]);
        hosts.insert(h);
        if (print)
            std::fprintf(stderr, "rank %d on %s\n", r, h.c_str());
    }
    const int distinct = static_cast<int>(hosts.size());
    if (distinct < p)
        std::fprintf(stderr, "warning: %d ranks share %d host(s); the assignment wants "
                             "one worker per node (mpirun --map-by node, see README)\n",
                     p, distinct);
    return distinct;
}

void print_csv_header() { std::printf("version,p,nodes,n,seconds,ok\n"); }

void print_csv_row(const std::string &version, int p, int nodes, int n, double seconds, bool ok)
{
    std::printf("%s,%d,%d,%d,%.6f,%d\n", version.c_str(), p, nodes, n, seconds, ok ? 1 : 0);
    std::fflush(stdout);
}

/*
I added more functions here that show up in both methods more than once
The file common.cpp is under the src folder, so i hope we are allowed to modify and add stuff to it
*/

int get_owner(const std::vector<int> &s, int k)
{
    int b = 0;
    while (k >= s[b + 1])
        ++b;
    return b;
}

gridshape get_gridshape(int p)
{
    // the way i made is that i use all the processes available
    // which might not be a perfect square partition
    // for example with 6 processes, it's going to be 2x3
    // if i force it to be square it will be 2x2 and 2 will not be utilized
    // forcing it to be square is not useful because in the benchmark run, the params given will go through a square number when everything else is the same
    // so if i force it to be square, then in the benchmark run, all the other process numbers will be the exact same run as its lower square int
    // like if i forced it to be square, then -n 5 6 7 8 will just snap back into a 2x2 because thats the lower square for those numbers
    // and those runs will be exactly like the 2x2 -n 4 run so it becomes redundant
    // to evaluate if a square is really better, than it you just need to isolate all the square -n values because all the others will be equivalent to that if we forced the partition to be square

    int r = 1;

    for (int i = 1; i * i <= p; ++i)
    {
        // check if i*i is less than p, which is the condition we want, i will hold the smallest root square int for p
        // why not just have it be px1 partition? becaue i still want it to be closest to a square, but including all processes
        if (p % i == 0)
        {
            r = i;
        }
    }
    return {r, p / r};
}
std::vector<int> split_points(int n, int parts)
{
    std::vector<int> s(parts + 1);

    const int q = n / parts;
    const int rem = n % parts;
    for (int b = 0; b <= parts; ++b)
        s[b] = b * q + std::min(b, rem);
    return s;
};