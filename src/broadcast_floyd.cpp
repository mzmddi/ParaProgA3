#include "floyd.hpp"

// Requirement 1: parallel Floyd with one-to-all broadcasts
// (Section 10.4.2, 2-D block mapping, Algorithm 10.4, Figures 10.7 and 10.8).
// See include/floyd.hpp for the exact contract.
//
// TODO(student): the whole parallel algorithm. Questions to settle first:
//   * Partition: the book uses a sqrt(p) x sqrt(p) grid of blocks. What do you
//     do for p = 2, 6, 8, 12, which are not squares (an r x c grid? 1-D rows?)
//     Whatever you choose, explain it and its cost in the report.
//   * Distribution: rank 0 holds the n x n matrix. How does each process get
//     its block when n is not a multiple of the grid size, or n < p?
//     (A 2-D block is not contiguous in a row-major matrix.)
//   * Iteration k: which process holds row k and which holds column k of your
//     block? Over which group of processes is each broadcast, and who is the
//     root? (MPI_Comm_split gives you a communicator per grid row / column.)
//   * Can you update your block in place while row k and column k are being
//     used? (What is d[k][k]?)
//   * Collection: how does rank 0 put the blocks back in the right place?
// The stub leaves d unchanged, so bin/broadcast reports ok=0.
void broadcast_floyd(std::vector<int>& d, int n, MPI_Comm comm) {
    (void)d;     // remove these lines when you implement the function
    (void)n;
    (void)comm;
}
