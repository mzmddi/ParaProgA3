// Unit tests for sequential_floyd (Google Test). sequential_floyd is given, so
// they pass from the start; they show how to test your own helpers.
//   make unit                                      run all tests
//   ./bin/unit_tests --gtest_filter='*Unreachable*'   run some of them
//
// Add your own tests here, e.g. for helper functions (block bounds, the owner
// of row k, the grid shape) once you have them.
#include "common.hpp"
#include "floyd.hpp"

#include <gtest/gtest.h>

namespace {

// Matrix with n nodes, no edges (INF) and 0 on the diagonal.
std::vector<int> empty_graph(int n) {
    std::vector<int> c(static_cast<std::size_t>(n) * n, INF);
    for (int i = 0; i < n; ++i) c[static_cast<std::size_t>(i) * n + i] = 0;
    return c;
}

int at(const std::vector<int>& d, int n, int i, int j) { return d[static_cast<std::size_t>(i) * n + j]; }

}  // namespace

TEST(SequentialFloyd, EmptyAndSingleNode) {
    std::vector<int> d;
    sequential_floyd(d, 0);
    EXPECT_TRUE(d.empty());
    d = {0};
    sequential_floyd(d, 1);
    EXPECT_EQ(d, std::vector<int>{0});
}

TEST(SequentialFloyd, IndirectPathBeatsDirectEdge) {
    // 0 -> 1 costs 10, but 0 -> 2 -> 1 costs 1 + 2 = 3.
    const int n = 3;
    std::vector<int> d = empty_graph(n);
    d[0 * n + 1] = 10;
    d[0 * n + 2] = 1;
    d[2 * n + 1] = 2;
    sequential_floyd(d, n);
    EXPECT_EQ(at(d, n, 0, 1), 3);
    EXPECT_EQ(at(d, n, 0, 2), 1);
    EXPECT_EQ(at(d, n, 2, 1), 2);
}

TEST(SequentialFloyd, LongChain) {
    // 0 -> 1 -> 2 -> ... -> n-1, every edge costs 1: needs every intermediate k.
    const int n = 40;
    std::vector<int> d = empty_graph(n);
    for (int i = 0; i + 1 < n; ++i) d[static_cast<std::size_t>(i) * n + i + 1] = 1;
    sequential_floyd(d, n);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) EXPECT_EQ(at(d, n, i, j), j >= i ? j - i : INF) << i << " -> " << j;
}

TEST(SequentialFloyd, ChainInReverseOrder) {
    // The same chain with the nodes numbered backwards: n-1 -> n-2 -> ... -> 0.
    const int n = 40;
    std::vector<int> d = empty_graph(n);
    for (int i = 1; i < n; ++i) d[static_cast<std::size_t>(i) * n + i - 1] = 1;
    sequential_floyd(d, n);
    EXPECT_EQ(at(d, n, n - 1, 0), n - 1);
    EXPECT_EQ(at(d, n, 0, n - 1), INF);
}

TEST(SequentialFloyd, UnreachableStaysInfAndNothingOverflows) {
    // Two components {0, 1} and {2, 3}: no path between them, so INF, and no
    // INF + cost may wrap around to a negative number.
    const int n = 4;
    std::vector<int> d = empty_graph(n);
    d[0 * n + 1] = 100;
    d[1 * n + 0] = 100;
    d[2 * n + 3] = 100;
    d[3 * n + 2] = 100;
    sequential_floyd(d, n);
    EXPECT_EQ(at(d, n, 0, 2), INF);
    EXPECT_EQ(at(d, n, 3, 1), INF);
    EXPECT_EQ(at(d, n, 0, 1), 100);
    for (int x : d) EXPECT_GE(x, 0);
}

TEST(SequentialFloyd, NoEdgesAtAll) {
    std::vector<int> d = random_graph(30, 0.0, 1);
    const std::vector<int> c = d;
    sequential_floyd(d, 30);
    EXPECT_EQ(d, c);
}

TEST(SequentialFloyd, CompleteGraph) {
    const std::vector<int> c = random_graph(60, 1.0, 2);
    std::vector<int> d = c;
    sequential_floyd(d, 60);
    EXPECT_TRUE(check_shortest_paths(c, d, 60));
}

// Random graphs of several sizes and densities, against the reference check.
class RandomGraph : public ::testing::TestWithParam<std::tuple<int, double>> {};

TEST_P(RandomGraph, MatchesReference) {
    const int n = std::get<0>(GetParam());
    const double density = std::get<1>(GetParam());
    for (unsigned seed : {1u, 2u, 3u}) {
        const std::vector<int> c = random_graph(n, density, seed);
        std::vector<int> d = c;
        sequential_floyd(d, n);
        EXPECT_TRUE(check_shortest_paths(c, d, n)) << "n=" << n << " density=" << density << " seed=" << seed;
    }
}

INSTANTIATE_TEST_SUITE_P(Sizes, RandomGraph,
                         ::testing::Combine(::testing::Values(2, 3, 7, 31, 64, 100, 257),
                                            ::testing::Values(0.02, 0.1, 0.5)));
