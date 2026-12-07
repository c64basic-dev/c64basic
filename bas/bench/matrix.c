/* Matrix product, as matrix.bas, written by hand in C: the same N and
   values, in double as the products do not fit in an int */
#include <stdio.h>

#define N 300

static double a[N + 1][N + 1], b[N + 1][N + 1], c[N + 1][N + 1];

int main(void)
{
    for (int i = 1; i <= N; ++i) {
        for (int j = 1; j <= N; ++j) {
            a[i][j] = i + j;
            b[i][j] = i * j - j;
        }
    }
    for (int i = 1; i <= N; ++i) {
        for (int j = 1; j <= N; ++j) {
            double s = 0;
            for (int k = 1; k <= N; ++k) {
                s += a[i][k] * b[k][j];
            }
            c[i][j] = s;
        }
    }
    double s = 0;
    for (int i = 1; i <= N; ++i) {
        s += c[i][i];
    }
    printf(" %.9g\n", s);
    return 0;
}
