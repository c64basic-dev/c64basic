/* Sieve of Eratosthenes, repeated, as sieve.bas, written by hand in C */
#include <stdio.h>

#define N 100000
#define R 500

static char f[N + 1];

int main(void)
{
    int count = 0;
    for (int t = 1; t <= R; ++t) {
        count = 0;
        for (int i = 2; i <= N; ++i) {
            f[i] = 1;
        }
        for (int i = 2; i <= N; ++i) {
            if (f[i]) {
                ++count;
                for (int j = i + i; j <= N; j += i) {
                    f[j] = 0;
                }
            }
        }
    }
    printf(" %d\n", count);
    return 0;
}
