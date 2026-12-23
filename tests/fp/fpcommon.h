/* Shared by the FP/SIMD stress guests: deterministic inputs and result hashing.
   Every line a program prints must be identical natively and under TigrUniversal. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef union {
    uint8_t b[16];
    uint16_t w[8];
    uint32_t d[4];
    uint64_t q[2];
    float f[4];
    double g[2];
} __attribute__((aligned(16))) V;

static int verbose;
static uint64_t seed = 0x9e3779b97f4a7c15ull;

static uint64_t rnd(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

static const uint32_t F32[] = {
    0x00000000, 0x80000000, 0x3f800000, 0xbfc00000, 0x7f800000, 0xff800000, 0x7fc00000, 0x7f800001,
    0xffc00001, 0x00000001, 0x807fffff, 0x00800000, 0x7f7fffff, 0xff7fffff, 0x4f000000, 0x5f000000,
    0xcf000000, 0x3f000000, 0x40200000, 0xc0200000, 0x4effffff, 0x3eaaaaab, 0x33800000, 0x4b000001,
};

static const uint64_t F64[] = {
    0x0000000000000000ull, 0x8000000000000000ull, 0x3ff0000000000000ull, 0xbff8000000000000ull,
    0x7ff0000000000000ull, 0xfff0000000000000ull, 0x7ff8000000000000ull, 0x7ff0000000000001ull,
    0xfff8000000000001ull, 0x0000000000000001ull, 0x800fffffffffffffull, 0x0010000000000000ull,
    0x7fefffffffffffffull, 0xffefffffffffffffull, 0x41e0000000000000ull, 0x43e0000000000000ull,
    0xc1e0000000000000ull, 0x3fe0000000000000ull, 0x4004000000000000ull, 0xc004000000000000ull,
    0x41dfffffffc00000ull, 0x3fd5555555555555ull, 0x36a0000000000000ull, 0x47efffffffffffffull,
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static V input(int i)
{
    V v;
    int k;
    switch (i % 5) {
    case 0:
        for (k = 0; k < 4; k++) v.d[k] = F32[rnd() % COUNT(F32)];
        break;
    case 1:
        for (k = 0; k < 2; k++) v.q[k] = F64[rnd() % COUNT(F64)];
        break;
    case 2:
        for (k = 0; k < 4; k++) v.f[k] = (float)((int64_t)(rnd() % 2000001) - 1000000) / 64.0f;
        break;
    case 3:
        for (k = 0; k < 16; k++) v.b[k] = (uint8_t)((rnd() & 1) ? rnd() : (rnd() & 1 ? 0x80 : 0x7f));
        break;
    default:
        v.q[0] = rnd();
        v.q[1] = rnd();
        break;
    }
    return v;
}

static uint64_t hash;

static void start(void)
{
    hash = 1469598103934665603ull;
}

static void feed(const void *p, size_t n)
{
    const uint8_t *b = p;
    while (n--) hash = (hash ^ *b++) * 1099511628211ull;
}

static void feed64(uint64_t v)
{
    feed(&v, 8);
}

static void report(const char *name)
{
    printf("%-22s %016llx\n", name, (unsigned long long)hash);
}
