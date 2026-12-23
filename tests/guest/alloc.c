/* malloc stress: many sizes, realloc across mmap (mremap), calloc, failure, many mappings. */
#define _GNU_SOURCE
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define SLOTS 600
static unsigned char *slot[SLOTS];
static size_t len[SLOTS];
static unsigned seed = 12345;

static unsigned rnd(void) {
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
}

static int intact(int i) {
    for (size_t k = 0; k < len[i]; k += 97)
        if (slot[i][k] != (unsigned char)(i + k))
            return 0;
    return 1;
}

static void fill(int i) {
    for (size_t k = 0; k < len[i]; k += 97)
        slot[i][k] = (unsigned char)(i + k);
}

int main(void) {
    int bad = 0;
    unsigned long long total = 0;
    for (int round = 0; round < 6000; round++) {
        int i = rnd() % SLOTS;
        size_t n = rnd() % 16 == 0 ? rnd() % 300000 : rnd() % 2000;
        if (slot[i]) {
            if (!intact(i))
                bad++;
            if (rnd() % 2) {
                free(slot[i]);
                slot[i] = 0;
                continue;
            }
            unsigned char *q = realloc(slot[i], n + 1);
            if (!q)
                return 2;
            slot[i] = q;
            len[i] = len[i] < n ? len[i] : n;
            if (!intact(i))
                bad++;
        } else {
            slot[i] = round % 3 ? malloc(n + 1) : calloc(1, n + 1);
            if (!slot[i])
                return 3;
            if (round % 3 == 0 && n && (slot[i][0] || slot[i][n / 2] || slot[i][n - 1]))
                bad++;
        }
        len[i] = n;
        fill(i);
        total += n;
    }
    for (int i = 0; i < SLOTS; i++)
        free(slot[i]);
    printf("stress bad %d total %llu\n", bad, total);

    size_t size = 1 << 18;
    unsigned char *g = malloc(size);
    memset(g, 7, size);
    while (size < (1 << 24)) {
        g = realloc(g, size * 2);
        if (!g)
            return 4;
        memset(g + size, 7, size);
        size *= 2;
    }
    unsigned long long sum = 0;
    for (size_t k = 0; k < size; k += 4096)
        sum += g[k];
    printf("grown %zu sum %llu\n", size, sum);
    g = realloc(g, 1000);
    printf("shrunk %d\n", g[999]);
    free(g);

    volatile size_t absurd = (size_t)1 << 46;
    errno = 0;
    void *none = malloc(absurd);
    printf("absurd %d %d\n", none == NULL, errno == ENOMEM);

    enum { MAPS = 3000 };
    static char *map[MAPS];
    for (int i = 0; i < MAPS; i++) {
        map[i] = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (map[i] == MAP_FAILED)
            return 5;
        map[i][5] = (char)i;
    }
    int wrong = 0;
    for (int i = 0; i < MAPS; i++)
        wrong += map[i][5] != (char)i;
    for (int i = 0; i < MAPS; i += 2)
        munmap(map[i], 4096);
    for (int i = 1; i < MAPS; i += 2) {
        wrong += map[i][5] != (char)i;
        munmap(map[i], 4096);
    }
    printf("maps wrong %d\n", wrong);

    char *m = mmap(0, 16384, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    memset(m, 1, 16384);
    printf("madvise %d\n", madvise(m, 4096, MADV_DONTNEED));
    printf("after %d %d\n", m[0], m[4096]);
    char *big = mremap(m, 16384, 65536, MREMAP_MAYMOVE);
    printf("mremap %d %d %d\n", big != MAP_FAILED, big[8192], big[40000]);
    printf("unmap %d\n", munmap(big, 65536));
    errno = 0;
    printf("mremap gone %d %d\n", mremap(big, 4096, 8192, MREMAP_MAYMOVE) == MAP_FAILED, errno == EFAULT);
    void *before = sbrk(0);
    printf("sbrk %d\n", before != (void *)-1);
    return 0;
}
