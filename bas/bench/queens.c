/* All solutions of N queens, by backtracking, as queens.bas, written by
   hand in C: the same search, without its GOTOs */
#include <stdio.h>
#include <stdlib.h>

#define N 11

int main(void)
{
    int q[N + 1] = { 0 };
    int count = 0;
    int r = 1;
    while (r > 0) {
        ++q[r];
        if (q[r] > N) {
            --r;
            continue;
        }
        int ok = 1;
        for (int i = 1; i < r && ok; ++i) {
            ok = q[i] != q[r] && abs(q[i] - q[r]) != r - i;
        }
        if (!ok) {
            continue;
        }
        if (r == N) {
            ++count;
        } else {
            q[++r] = 0;
        }
    }
    printf(" %d\n", count);
    return 0;
}
