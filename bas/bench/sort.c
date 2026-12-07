/* Shell sort of random numbers, repeated, as sort.bas, written by hand in
   C: the same gaps and work, with numbers from another generator, as
   integers in double as RND gives them */
#include <stdio.h>
#include <stdlib.h>

#define N 100000
#define R 10

static double a[N + 1];

int main(void)
{
    for (int t = 1; t <= R; ++t) {
        for (int i = 1; i <= N; ++i) {
            a[i] = (double)(rand() % 1000000);
        }
        for (int g = N / 2; g >= 1; g /= 2) {
            for (int i = g + 1; i <= N; ++i) {
                double v = a[i];
                int j = i;
                while (j > g && a[j - g] > v) {
                    a[j] = a[j - g];
                    j -= g;
                }
                a[j] = v;
            }
        }
    }
    int s = 0;
    for (int i = 2; i <= N; ++i) {
        s += a[i - 1] > a[i];
    }
    printf(" %d %d\n", s, a[1] <= a[N] ? -1 : 0);
    return 0;
}
