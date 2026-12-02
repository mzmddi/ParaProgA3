#include "floyd.hpp"
#include <mpi.h>
#include <algorithm>
#include <cmath>
#include <vector>
// #include <iostream>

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

struct gridshape_1
{
    int r, c;
};
// because i designed two ways to create a grid, i need a simple struct to hold the shape outside of the way the shape is made
// so for example if i do a perfect square portion, r = c
// but if i choose to keep all processes, maybe r != c (example with prime number processes like 7 it'll be just column blocks)

gridshape_1 use_all_processes_1(int p)
{
    int r = 1;

    for (int i = static_cast<int>(std::sqrt(static_cast<double>(p))); i >= 1; --i)
    {
        if (p % i == 0)
        {
            r = i;
            break;
        }
    }
    return {r, p / r};
}

gridshape_1 make_square_1(int p)
{
    int q = static_cast<int>(std::sqrt(static_cast<double>(p)));
    while ((q + 1) * (q + 1) <= p)
    {
        ++q;
    }
    while (q * q > p)
    {
        --q;
    }
    return {q, q};
};

// std::vector<int>
std::vector<int> split_points_1(int n, int parts)
{
    /*
    Helper function => get the sizes for each block, cause n might not be able to cleanly divide by r or c
    so not all blocks might have the same exact numbers of rows and columns, they might have 1 more if theres leftovers in the division
    */
    std::vector<int> s(parts + 1);

    const int q = n / parts;
    const int rem = n % parts;
    for (int b = 0; b <= parts; ++b)
        s[b] = b * q + std::min(b, rem);
    return s;
};

int owner_1(const std::vector<int> &s, int k)
{
    int b = 0;
    while (k >= s[b + 1])
        ++b;
    return b;
}

void broadcast_floyd(std::vector<int> &d, int n, MPI_Comm comm)
{
    int wrank, wp;
    MPI_Comm_rank(comm, &wrank);
    MPI_Comm_size(comm, &wp);
    // getting the world process rank and world size
    // the number of processors to use might change later, so we need to get the world view first

    gridshape_1 m = use_all_processes_1(wp);
    // gridshape m = make_square_1(wp);

    // if (wrank == 0)
    // {
    //     std::cout << m.r << " x " << m.c << std::endl;
    // }

    const int r = m.r;
    const int c = m.c;

    MPI_Comm partition;
    MPI_Comm_split(comm, wrank < r * c ? 0 : MPI_UNDEFINED, wrank, &partition);
    if (partition == MPI_COMM_NULL)
    {
        // if the rank you are now doesnt belong to the comm partition created after the shape r x c then process needs to quit since it is not needed
        // but if we chose to use all p then this should never happen
        // this is only when we try to make perfect square partitions and then because of the numbering, we get some p not utilised (like 5 is just 2x2 and 1 is not used)
        return;
    }

    int partition_rank, partition_size;
    MPI_Comm_rank(partition, &partition_rank);
    MPI_Comm_size(partition, &partition_size);
    // the size just comes back to r*c , but depending on how the gridshape is made, it might not be total amount of processors from the begining

    const int bi = partition_rank / c;
    const int bj = partition_rank % c;
    // gives the coordinates of the block
    // like bi, bj = 0 means its block (0,0) of the block
    // its based on your rank in the partition space

    const std::vector<int> rs = split_points_1(n, r);
    const std::vector<int> cs = split_points_1(n, c);
    // giving the total size of one dimension (its square so its for both dimensions) of the matrix, and either r or c
    // to calculate where the bounderies are
    // rs and cs are basically how much of the row/col is in each partition block
    // the block (0,0) has rs[0] rows and cs[0] rows and so on.

    const int bh = rs[bi + 1] - rs[bi];
    const int bw = cs[bj + 1] - cs[bj];
    // based on the block coordinates the rank calculated for itself
    // its now calculating the height and width of its block based on the actual n
    // so block (0,0) will have a height (number of rows) equal to the equation
    // everyone will have their own values cause its all based on partition_rank so the number they have is for themselves

    MPI_Comm rowc, colc;
    MPI_Comm_split(partition, bi, bj, &rowc);
    MPI_Comm_split(partition, bj, bi, &colc);
    /*
    creating a lot of comms here
    basically one line creates a comm for each block that has the same bi values
    bi bj is the coordinate of the block based on the block partition => 2x2 has 0 1 and 0 1
    so every process (which is the same as the partition block) that is in the same row bi gets put into the same comm
    the second line does the same thing, but for the column, so everyone that has the same bj which is the j coordinate for the blocl
    gets put in the same comm.
    every process has 2 comm to use, one sharing with its entire block row, the other sharing with its entire block column
    rowc is the comm for your block row and colc is the comm for your block comm
    to give an idea, for a 2x2 block partition, there should be 2 rowc and 2 colc, and the total number of combinarions of those 2 should be 4
    */

    std::vector<int> counts(partition_size, 0);
    std::vector<int> displs(partition_size, 0);
    std::vector<int> packed;
    /*
    rank 0 has the whole matrix as one flat row-major vector, but each process needs its own 2D block, and a 2D block is not contiguous in memory (there are other blocks' elements in between its rows). also, when n doesnt divide evenly the blocks have different sizes
    so to scatter at the start and gather at the end, we need to tell MPI how many elements each process gets and where they are. these 3 vectors do that, and are only filled in by rank 0.

    counts => how many ints each process receives, one entry per process.
              it's the block height * block width of that process (can be different per rank)

    displs => where each process's data starts inside packed, counted in elements from the
              start. it's the running total of the counts before it (so displs[q] is the sum)

    packed => a reordered copy of the matrix where each process's block is stored contiguously,
              one block after the other in rank order. needed because Scatterv can only send
              contiguous chunks. the Gatherv at the end fills it back up and rank 0 copies the
              blocks back into their right place in d
    */

    if (partition_rank == 0)
    {
        // only rank 0 builds the packed std::vector

        packed.resize(static_cast<std::size_t>(n) * n);
        int off = 0;
        // offset to calculate where the next block needs to start

        for (int q = 0; q < partition_size; ++q)
        {
            // going over every active p

            const int qi = q / c;
            const int qj = q % c;
            const int h = rs[qi + 1] - rs[qi];
            const int w = cs[qj + 1] - cs[qj];
            /*
            doing the calculations again, but this time, its just rank 0 doing to know it for all the other ranks
            if i used the same values as before, it'll be jsut for rank 0
            */

            counts[q] = h * w;
            // how many elements is found in this block
            // the block is based on the partition size calculations
            // the same one used with others so since its the same calc, there's no miscommunication in rank 0 with this
            // counts stores the sizes of each block, the position of the value in the index is the block, so index 1 is block with partition_rank = 1 including itself rank 0

            displs[q] = off;
            // you add the offset in the displ so that you know how much you need to move to get after this process
            // you update off couple lines down

            for (int i = 0; i < h; ++i)
            {
                std::copy_n(d.begin() + static_cast<std::size_t>(rs[qi] + i) * n + cs[qj], w, packed.begin() + off + static_cast<std::size_t>(i) * w);

                /*
                copy the elements in the block from the original matrix to the packed vector as one line.
                the block is 2d, so in the original std::vector, the block is a couple elements in one row, then a couple in another row, etc etc
                it's not a single chunk of the std::vector
                this puts all the elements in the block next to other, basically as if each block is its own matrix, and the packed vector contains all the little blocks one after the other
                */
            }
            // at the end, rank 0 basically does the inverse of the function and just puts all the elements back to where they were originally
            off += h * w;
            // update the offset so that you know how much space this block takes
        }
    }
    std::vector<int> loc(static_cast<std::size_t>(bh) * bw);
    // this is the local block for a rank
    // all the ranks will have diffferent values here
    // the size of this is the size of the partition block of the rank

    MPI_Scatterv(packed.data(), counts.data(), displs.data(), MPI_INT, loc.data(), bh * bw, MPI_INT, 0, partition);
    /*
    its sending packed, but for everyone except rank, its empty, since only rank 0 has the data, only it sends
    counts is the size of each message to send
    disp is where each buffer should start to send
    loc is the receiving data
    bhbw is how much this rank is suppose to receive
    root 0 is who is sending this all to everyone
    */

    std::vector<int> rowk(bw);
    std::vector<int> colk(bh);
    /*
    the two vectors for the values in the kth loop
    theyre basically reused everytime as the k changes
    */

    for (int k = 0; k < n; ++k)
    {
        // this is the main loop for going through k nodes like in the sequential
        // everything that i did before this point is just setting up the world and stuff like that

        const int kr = owner_1(rs, k);
        const int kc = owner_1(cs, k);
        // uses the helper function i made earlier to get the coordinates of the block containing the row column k
        // this basically helps the processes divided into blocks to know if the k row column is inside their block or not

        if (bi == kr)
        {
            // if you have the k inside your block, but relative to the rows

            std::copy_n(loc.begin() + static_cast<std::size_t>(k - rs[bi]) * bw, bw, rowk.begin());
            // copy the kth row of your block into the rowk that your gonna send to others
        }
        MPI_Bcast(rowk.data(), bw, MPI_INT, kr, colc);
        // either you have the kth row and u send it to everyone, or you receive it from another process
        // this is only in the colc communicator

        if (bj == kc)
        {
            for (int i = 0; i < bh; ++i)
            {
                colk[i] = loc[static_cast<std::size_t>(i) * bw + (k - cs[bj])];
            }
        }
        MPI_Bcast(colk.data(), bh, MPI_INT, kc, rowc);
        // basically same exact thing as last time but this time its for the kth column, check if you have it, if you do you copy into the buffer and send it,
        // if you dont have it, you expect to receive it from the rank that has it through your communicator world

        for (int i = 0; i < bh; ++i)
        {
            // this is the calculation part done by each process inside its own block
            // to calculate the shortest path for its own elements
            // this can only be done after everyone broadcasts the kth row and the kth col needed for d[ik] + d[kj]
            // basically the process needs 3 values : d[ij] which is in its own block, d[ik] which it may or may not have received depending on if it was the sender or the receiver earlier
            // and d[kj] which again may or may not have received

            const int dik = colk[i];

            if (dik >= INF)
            {
                continue;
                // if the dik is infinite then dik + dkj is also infinite, so it cannot be smaller than dij even if dij is itself infinite, so early stopping saves us like a few clock cycles (i hope i think)
            }
            int *li = loc.data() + static_cast<std::size_t>(i) * bw;
            // pointer to the data in question
            // instead of recalculating i *bw + j in the loop below

            for (int j = 0; j < bw; ++j)
            {
                li[j] = std::min(li[j], dik + rowk[j]);
                // basically for every column element in the same row in the outer loop,
                // do the equation in class, keep minimum of dij or dik+dkj
            }
        }
        // when this loop finishes it finishes all elements in the block, it went row by row, and inside each row loop it went col by col
        // everyone updates their own loc std::vector which is smaller in size
    }

    MPI_Gatherv(loc.data(), bh * bw, MPI_INT, packed.data(), counts.data(), displs.data(), MPI_INT, 0, partition);
    /*
    after all the processes calculated their blocks looping through k
    all the local loc std::vector needs to be put back together into the same packed std::vector as before
    so, it's basically the inverse operation of the scatter done earlier
    */

    if (partition_rank == 0)
    {
        for (int q = 0; q < partition_size; ++q)
        {
            const int qi = q / c, qj = q % c;
            const int h = rs[qi + 1] - rs[qi], w = cs[qj + 1] - cs[qj];
            for (int i = 0; i < h; ++i)
            {
                std::copy_n(packed.begin() + displs[q] + static_cast<std::size_t>(i) * w, w, d.begin() + static_cast<std::size_t>(rs[qi] + i) * n + cs[qj]);
            }
        }
    }
    // this is again the inverse of the rank == 0 if statement from earlier
    // it basically takes the elements of packed, and puts back the values corresponding to the correct mapping in the original std::vector

    MPI_Comm_free(&rowc);
    MPI_Comm_free(&colc);
    MPI_Comm_free(&partition);
}