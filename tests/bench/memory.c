/* Loads and stores: sieve of Eratosthenes and insertion sort. */
#include <stdio.h>
#include <string.h>

static unsigned char composite[400000];
static int a[3000];

int main(void) {
    int count = 0;
    for (int round = 0; round < 3; round++) {
        memset(composite, 0, sizeof composite);
        count = 0;
        for (int i = 2; i < 400000; i++) {
            if (composite[i]) continue;
            count++;
            for (int j = i + i; j < 400000; j += i) composite[j] = 1;
        }
    }
    unsigned seed = 1;
    for (int i = 0; i < 3000; i++) {
        seed = seed * 1103515245u + 12345u;
        a[i] = (int)(seed >> 8);
    }
    for (int i = 1; i < 3000; i++) {
        int v = a[i], j = i - 1;
        while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; }
        a[j + 1] = v;
    }
    printf("memory %d %d %d\n", count, a[0], a[2999]);
    return 0;
}
