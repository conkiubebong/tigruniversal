/* CPU bound work split over threads: the same total whatever their number, so the run time shows
   the speedup. usage: compute THREADS [PARTS] */
#include "../threads/common.h"

#define MAX 64

static long parts = 64;
static long next_part;
static uint64_t results[1024];

/* Integer mixing over a private table larger than the translator's write window is common. */
static uint64_t part(long n) {
    static _Thread_local uint32_t table[4096];
    uint64_t x = 0x9E3779B97F4A7C15ULL * (uint64_t)(n + 1);
    for (int i = 0; i < 4096; i++) table[i] = (uint32_t)(i * 2654435761u + n);
    for (long i = 0; i < 1500000; i++) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        uint32_t *slot = &table[x & 4095];
        *slot += (uint32_t)(x >> 32);
        x += *slot * 0x2545F4914F6CDD1DULL;
    }
    return x;
}

static void *work(void *arg) {
    for (;;) {
        long n = __atomic_fetch_add(&next_part, 1, __ATOMIC_SEQ_CST);
        if (n >= parts) return arg;
        results[n] = part(n);
    }
}

int main(int argc, char **argv) {
    pthread_t t[MAX];
    long threads = argc > 1 ? atol(argv[1]) : 4;
    if (argc > 2) parts = atol(argv[2]);
    CHECK(threads >= 1 && threads <= MAX && parts >= 1 && parts <= 1024);
    for (long i = 0; i < threads; i++) OK(pthread_create(&t[i], NULL, work, NULL));
    for (long i = 0; i < threads; i++) OK(pthread_join(t[i], NULL));
    uint64_t sum = 0;
    for (long i = 0; i < parts; i++) sum = sum * 31 + results[i];
    printf("parts %ld sum %016llx\n", parts, (unsigned long long)sum);
    return 0;
}
