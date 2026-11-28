// floyd.hpp -- THE PART YOU IMPLEMENT.
// sequential_floyd is given; the two parallel functions are stubs in src/.
// The programs in apps/ already call them, time them and verify their output.
//
// Matrices are n x n, row-major, in a std::vector<int>: entry (i, j) is
// d[i * n + j]. On input d holds the edge costs c[i][j] (INF = no edge,
// 0 on the diagonal); on output d[i][j] must be the cost of the shortest path
// from i to j (INF if j cannot be reached from i). All costs are >= 0.
#pragma once

#include <mpi.h>

#include <limits>
#include <vector>

// "No path". Half of INT_MAX, so that INF + INF still fits in an int.
constexpr int INF = std::numeric_limits<int>::max() / 2;

// Sequential Floyd (Algorithm 10.3, Equation 12.6), in place. GIVEN (not
// graded): src/sequential_floyd.cpp. Every speedup of Requirements 3 and 4 is
// T_sequential / T_parallel, and you can reuse its loops as the local
// computation of the parallel versions. Tested by tests/test_sequential.cpp.
void sequential_floyd(std::vector<int>& d, int n);

// Requirement 1: parallel Floyd, updated costs distributed with one-to-all
// BROADCASTS (Section 10.4.2, Algorithm 10.4).
// Implemented in src/broadcast_floyd.cpp.
//
// Called by every process of `comm` (any size p: 1, 2, 4, 6, 8, 12, 16, ...).
// `n` is the same on every rank. On rank 0, `d` holds the cost matrix and must
// hold the shortest-path matrix on return. On the other ranks `d` is empty and
// is ignored. Everything in between is yours: how the matrix is partitioned
// (rows? 2-D blocks? what grid when p is not a square?), distributing it,
// the n iterations, and collecting the result on rank 0.
void broadcast_floyd(std::vector<int>& d, int n, MPI_Comm comm);

// Requirement 2: parallel Floyd, updated costs PIPELINED with one-to-one
// messages between neighbouring processes (Section 10.4.2, "Speeding Things
// Up", Figure 10.9). No broadcasts and no barriers inside the k loop.
// Implemented in src/pipelined_floyd.cpp. Same contract as broadcast_floyd.
void pipelined_floyd(std::vector<int>& d, int n, MPI_Comm comm);
