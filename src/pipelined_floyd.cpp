#include "floyd.hpp"
#include "common.hpp"
#include <iostream>
#include <algorithm>
#include <cmath>
#include <cstddef>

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

// std::vector<int>
std::vector<int> split_points_2(int n, int parts)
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

void pipelined_floyd(std::vector<int> &d, int n, MPI_Comm comm)
{
    int wrank, wp;
    MPI_Comm_rank(comm, &wrank);
    MPI_Comm_size(comm, &wp);
    // getting the world process rank and world size
    // the number of processors to use might change later, so we need to get the world view first

    gridshape m = get_gridshape(wp);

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

    const std::vector<int> rs = split_points_2(n, r);
    const std::vector<int> cs = split_points_2(n, c);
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
    std::vector<int> rowk_n(bw);
    std::vector<int> colk_n(bh);
    /*
    the two vectors for the values in the kth loop
    theyre basically reused everytime as the k changes
    */

    const int up = (bi > 0) ? bi - 1 : MPI_PROC_NULL;
    const int down = (bi < r - 1) ? bi + 1 : MPI_PROC_NULL;
    const int left = (bj > 0) ? bj - 1 : MPI_PROC_NULL;
    const int right = (bj < c - 1) ? bj + 1 : MPI_PROC_NULL;
    const int tag = 0;
    // the else case for any of them is MPI_PROC_NULL
    // so if there is no up down, left or right its just MPI proc null
    // that's just a black hole destination or send
    // so that i dont have to code an if else statement to check everytime if there is a destination or source when there is not on top of all the if else statements needed to do
    // i can just use this code for all mpi copies, and if there is no neighbor in that direction, then it'll just not send it or not recv it
    // also, this isnt relative to the world, it's the block coordinate system, so right is not the right element, it's the right block

    auto row_xchg = [&](int k, std::vector<int> &buf, MPI_Request *rq)
    {
        const int kr = get_owner(rs, k);
        if (bi == kr)
        {
            std::copy_n(loc.begin() + static_cast<std::size_t>(k - rs[bi]) * bw, bw, buf.begin());
            MPI_Isend(buf.data(), bw, MPI_INT, up, tag, colc, &rq[0]);
            MPI_Isend(buf.data(), bw, MPI_INT, down, tag, colc, &rq[1]);
        }
        else if (bi < kr)
        {
            MPI_Recv(buf.data(), bw, MPI_INT, down, tag, colc, MPI_STATUS_IGNORE);
            MPI_Isend(buf.data(), bw, MPI_INT, up, tag, colc, &rq[0]);
        }
        else
        {
            MPI_Recv(buf.data(), bw, MPI_INT, up, tag, colc, MPI_STATUS_IGNORE);
            MPI_Isend(buf.data(), bw, MPI_INT, down, tag, colc, &rq[1]);
        }
    };

    auto col_xchg = [&](int k, std::vector<int> &buf, MPI_Request *rq)
    {
        const int kc = get_owner(cs, k);
        if (bj == kc)
        {
            for (int i = 0; i < bh; ++i)
                buf[i] = loc[static_cast<std::size_t>(i) * bw + (k - cs[bj])];
            MPI_Isend(buf.data(), bh, MPI_INT, left, tag, rowc, &rq[2]);
            MPI_Isend(buf.data(), bh, MPI_INT, right, tag, rowc, &rq[3]);
        }
        else if (bj < kc)
        {
            MPI_Recv(buf.data(), bh, MPI_INT, right, tag, rowc, MPI_STATUS_IGNORE);
            MPI_Isend(buf.data(), bh, MPI_INT, left, tag, rowc, &rq[2]);
        }
        else
        {
            MPI_Recv(buf.data(), bh, MPI_INT, left, tag, rowc, MPI_STATUS_IGNORE);
            MPI_Isend(buf.data(), bh, MPI_INT, right, tag, rowc, &rq[3]);
        }
    };

    MPI_Request reqs[4] = {MPI_REQUEST_NULL, MPI_REQUEST_NULL, MPI_REQUEST_NULL, MPI_REQUEST_NULL};
    MPI_Request nreqs[4] = {MPI_REQUEST_NULL, MPI_REQUEST_NULL, MPI_REQUEST_NULL, MPI_REQUEST_NULL};

    row_xchg(0, rowk, reqs);
    col_xchg(0, colk, reqs);
    // for k == 0 at the start before the loop

    for (int k = 0; k < n; ++k)
    {
        const bool has_next = (k + 1 < n);
        const int kr1 = has_next ? get_owner(rs, k + 1) : -1;
        const int kc1 = has_next ? get_owner(cs, k + 1) : -1;

        // LOOKAHEAD: owners of row/col k+1 update just that row/col first, then send it right away
        if (has_next && bi == kr1)
        {
            const int li_idx = k + 1 - rs[bi];
            const int dik = colk[li_idx];
            if (dik < INF)
            {
                int *li = loc.data() + static_cast<std::size_t>(li_idx) * bw;
                for (int j = 0; j < bw; ++j)
                    li[j] = std::min(li[j], dik + rowk[j]);
            }
            row_xchg(k + 1, rowk_n, nreqs);
        }
        if (has_next && bj == kc1)
        {
            const int lj = k + 1 - cs[bj];
            const int rkj = rowk[lj];
            for (int i = 0; i < bh; ++i)
            {
                if (colk[i] < INF)
                {
                    int &x = loc[static_cast<std::size_t>(i) * bw + lj];
                    x = std::min(x, colk[i] + rkj);
                }
            }
            col_xchg(k + 1, colk_n, nreqs);
        }

        int flag;
        for (int i = 0; i < bh; ++i)
        {
            if (i % 128 == 0)
            {
                MPI_Testall(4, reqs, &flag, MPI_STATUSES_IGNORE);
                MPI_Testall(4, nreqs, &flag, MPI_STATUSES_IGNORE);
            }
            const int dik = colk[i];
            if (dik >= INF)
                continue;
            int *li = loc.data() + static_cast<std::size_t>(i) * bw;
            for (int j = 0; j < bw; ++j)
                li[j] = std::min(li[j], dik + rowk[j]);
        }

        // non-owners receive/forward k+1 now (owners already sent it above)
        if (has_next)
        {
            if (bi != kr1)
                row_xchg(k + 1, rowk_n, nreqs);
            if (bj != kc1)
                col_xchg(k + 1, colk_n, nreqs);
        }

        MPI_Waitall(4, reqs, MPI_STATUSES_IGNORE);

        if (has_next)
        {
            rowk.swap(rowk_n);
            colk.swap(colk_n);
            for (int q = 0; q < 4; ++q)
            {
                reqs[q] = nreqs[q];
                nreqs[q] = MPI_REQUEST_NULL;
            }
        }
    }

    // for (int k = 0; k < n; ++k)
    // {
    //     // const int kr = get_owner(rs, k);
    //     // const int kc = get_owner(cs, k);
    //     // // just like in the broadcast, the ranks need to know if they have the kth row column in their block or not

    //     MPI_Request reqs[4] = {MPI_REQUEST_NULL, MPI_REQUEST_NULL, MPI_REQUEST_NULL, MPI_REQUEST_NULL};
    //     // since the rank is going to send a nonblocking send later, I store the 4 requests in this array
    //     // theres 4 of them for the 4 directions
    //     // 0 => kth row going up
    //     // 1 => kth row going down
    //     // 2 => kth column left
    //     // 3 => kth column right
    //     // each round of kth node, the rank needs a fresh batch of requests

    //     if (bi == kr)
    //     {
    //         // if the ranks row coordinate matches the kth row, the process has a piece that needs to travel through the rows up and down in the col comm

    //         std::copy_n(loc.begin() + static_cast<std::size_t>(k - rs[bi]) * bw, bw, rowk.begin());
    //         MPI_Isend(rowk.data(), bw, MPI_INT, up, tag, colc, &reqs[0]);
    //         MPI_Isend(rowk.data(), bw, MPI_INT, down, tag, colc, &reqs[1]);
    //         // the rank sends it up and down so 2 isend
    //     }
    //     else if (bi < kr)
    //     {
    //         // the kth row is higher in number, so in the matrix, it's lower, so this rank is higher
    //         // this rank will receive the data from below
    //         MPI_Recv(rowk.data(), bw, MPI_INT, down, tag, colc, MPI_STATUS_IGNORE);
    //         MPI_Isend(rowk.data(), bw, MPI_INT, up, tag, colc, &reqs[0]);
    //         // and then the rank needs to send it back up towards a lower row value
    //     }
    //     else
    //     {
    //         // the kth row is above the rank so it has to be received from above and passed down below afterwards
    //         MPI_Recv(rowk.data(), bw, MPI_INT, up, tag, colc, MPI_STATUS_IGNORE);
    //         MPI_Isend(rowk.data(), bw, MPI_INT, down, tag, colc, &reqs[1]);
    //     }

    //     // this was all the vertical movements of the passing of data

    //     if (bj == kc)
    //     {
    //         // if the rank is the rank holding the kth row
    //         for (int i = 0; i < bh; ++i)
    //         {
    //             colk[i] = loc[static_cast<std::size_t>(i) * bw + (k - cs[bj])];
    //         }
    //         MPI_Isend(colk.data(), bh, MPI_INT, left, tag, rowc, &reqs[2]);
    //         MPI_Isend(colk.data(), bh, MPI_INT, right, tag, rowc, &reqs[3]);
    //         // if has to send it both up and down to propagate it
    //         // depending on where it is, like at the end if its the last kth row, the down might be just MPI_PROC_NULL
    //     }
    //     else if (bj < kc)
    //     {
    //         // if the rank has a column lower than the kth col so its on the left of the kth col
    //         // it will receive the kth col data from the right

    //         MPI_Recv(colk.data(), bh, MPI_INT, right, tag, rowc, MPI_STATUS_IGNORE);
    //         MPI_Isend(colk.data(), bh, MPI_INT, left, tag, rowc, &reqs[2]);
    //         // and it will send it to the left
    //     }
    //     else
    //     {
    //         MPI_Recv(colk.data(), bh, MPI_INT, left, tag, rowc, MPI_STATUS_IGNORE);
    //         MPI_Isend(colk.data(), bh, MPI_INT, right, tag, rowc, &reqs[3]);
    //         // the rnk is on the right of the kth row, so it is receiving it from the left
    //         // and then passing it to the right
    //     }

    //     /*
    //     because i did the MPI_PROC_NULL thing above for the up down left and right
    //     the end cases are already handled
    //     if the rank is at the end of a row or col, or at the begining, then some dest or source will just be MPI_PROC_NULL so it will not crash when it doesnt have a neighbor
    //     */
    //     int flag;
    //     for (int i = 0; i < bh; ++i)
    //     {
    //         // this is for updating the ranks own block, it's the same process as the broaddcast, since the difference beytween them is just the way the data for the kth node is sent throughout each section.
    //         const int dik = colk[i];
    //         if (dik >= INF)
    //         {
    //             continue;
    //         }
    //         int *li = loc.data() + static_cast<std::size_t>(i) * bw;
    //         for (int j = 0; j < bw; ++j)
    //         {
    //             li[j] = std::min(li[j], dik + rowk[j]);
    //         }

    //         if (i % 128 == 0)
    //         {
    //             MPI_Testall(4, reqs, &flag, MPI_STATUSES_IGNORE);
    //         }
    //         // without it, and then with it to compare
    //     }
    //     // this entire loop stays the same as the broadcast

    //     MPI_Waitall(4, reqs, MPI_STATUSES_IGNORE);
    //     // everyone needs to wait because mpi_sendI is nonblocking
    //     // so when the iteration loop for k finishes, some ranks with maybe easier blocks to calculate will continue, and send or expect to receive data for the next k
    //     // but if the next process holding k is not ready it might cause corrupted data being sent over
    //     // this is just a sync method attached to the mpi_sendI
    // }
    // MPI_Gatherv(loc.data(), bh * bw, MPI_INT, packed.data(), counts.data(), displs.data(), MPI_INT, 0, partition);
    // /*
    // after all the processes calculated their blocks looping through k
    // all the local loc std::vector needs to be put back together into the same packed std::vector as before
    // so, it's basically the inverse operation of the scatter done earlier
    // */

    // if (partition_rank == 0)
    // {
    //     for (int q = 0; q < partition_size; ++q)
    //     {
    //         const int qi = q / c, qj = q % c;
    //         const int h = rs[qi + 1] - rs[qi], w = cs[qj + 1] - cs[qj];
    //         for (int i = 0; i < h; ++i)
    //         {
    //             std::copy_n(packed.begin() + displs[q] + static_cast<std::size_t>(i) * w, w, d.begin() + static_cast<std::size_t>(rs[qi] + i) * n + cs[qj]);
    //         }
    //     }
    // }
    // // this is again the inverse of the rank == 0 if statement from earlier
    // // it basically takes the elements of packed, and puts back the values corresponding to the correct mapping in the original std::vector

    MPI_Comm_free(&rowc);
    MPI_Comm_free(&colc);
    MPI_Comm_free(&partition);
}
