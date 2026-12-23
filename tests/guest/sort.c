/* qsort, bsearch and a comparison through function pointers. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int by_int(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}

static int by_name(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static int by_double(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

int main(void) {
    enum { N = 5000 };
    static int v[N];
    static double d[N];
    unsigned seed = 1;
    for (int i = 0; i < N; i++) {
        seed = seed * 1103515245u + 12345u;
        v[i] = (int)(seed >> 8) % 100000;
        d[i] = v[i] / 7.0 - 1000.0;
    }
    qsort(v, N, sizeof v[0], by_int);
    qsort(d, N, sizeof d[0], by_double);
    unsigned long long h = 0;
    for (int i = 0; i < N; i++)
        h = h * 31 + (unsigned)v[i];
    printf("ints %d %d %d %llu\n", v[0], v[N / 2], v[N - 1], h);
    printf("doubles %.6f %.6f %.6f\n", d[0], d[N / 2], d[N - 1]);
    int key = v[1234];
    int *hit = bsearch(&key, v, N, sizeof v[0], by_int);
    printf("bsearch %d\n", hit && *hit == key);
    const char *names[] = {"pear", "apple", "fig", "date", "banana", "cherry"};
    qsort(names, 6, sizeof names[0], by_name);
    for (int i = 0; i < 6; i++)
        printf("%s ", names[i]);
    printf("\n");
    return 0;
}
