#include "floyd.hpp"

#include <algorithm>
#include <cstddef>

// Sequential Floyd (Algorithm 10.3, Equation 12.6), GIVEN: it is the baseline
// T_sequential of every speedup in Requirements 3 and 4, and it is not graded.
// Feel free to reuse its inner loops as the local computation of your
// parallel versions, so that the speedup compares the same arithmetic.
//
// Two details worth reading:
//   * In place: one matrix is enough (Problem 10.6). During iteration k,
//     d[k][j] = min(d[k][j], d[k][k] + d[k][j]) and d[k][k] = 0, so row k and
//     column k do not change. Row k is copied anyway so that the compiler
//     knows the inner loop reads and writes different arrays (vectorizes).
//   * No overflow: rows with d[i][k] = INF are skipped, and INF + INF still
//     fits in an int (include/floyd.hpp). Costs are >= 0 in this assignment.
void sequential_floyd(std::vector<int> &d, int n)
{
    std::vector<int> rowk(static_cast<std::size_t>(n));
    for (int k = 0; k < n; ++k)
    {
        std::copy_n(d.begin() + static_cast<std::ptrdiff_t>(k) * n, n, rowk.begin());
        for (int i = 0; i < n; ++i)
        {
            int *di = d.data() + static_cast<std::size_t>(i) * n;
            const int dik = di[k];
            if (dik >= INF)
                continue; // no path i -> k: nothing to improve
            for (int j = 0; j < n; ++j)
                di[j] = std::min(di[j], dik + rowk[j]);
        }
    }
}
