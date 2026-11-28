#include "floyd.hpp"

// Requirement 2: parallel Floyd with the updated costs pipelined through
// one-to-one messages (Section 10.4.2, "Speeding Things Up", Figure 10.9).
// See include/floyd.hpp for the exact contract.
//
// TODO(student): the same partition, distribution and collection as
// broadcast_floyd (share the code if you like), but iteration k must not use
// a broadcast or a barrier. Questions to settle:
//   * Who sends row k / column k first, and to which neighbours?
//   * A process that receives a piece forwards it to the neighbour on the
//     other side. Who does not forward (Figure 10.9)?
//   * A process starts iteration k as soon as its own pieces have arrived, so
//     neighbours may be in different iterations. How do you avoid a deadlock
//     (blocking sends to a neighbour that is waiting for someone else)?
//   * If you use MPI_Isend, the buffer must not change until the send is
//     complete. When is it safe to reuse it?
//   * How does a receiver know that a message belongs to iteration k and not
//     k + 1? (Tags, or MPI's non-overtaking rule.)
// The stub leaves d unchanged, so bin/pipelined reports ok=0.
void pipelined_floyd(std::vector<int>& d, int n, MPI_Comm comm) {
    (void)d;     // remove these lines when you implement the function
    (void)n;
    (void)comm;
}
