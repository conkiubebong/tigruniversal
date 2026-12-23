/* Ordinary loops that gcc auto-vectorizes (-O2/-O3), plus __int128, atomics and builtins. */
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 1027

static uint64_t seed = 99;
static uint64_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }

static uint64_t hash(const void *p, size_t n)
{
    const uint8_t *b = p;
    uint64_t h = 1469598103934665603ull;
    while (n--) h = (h ^ *b++) * 1099511628211ull;
    return h;
}

#define KERNELS(T, S) \
    static T a_##S[N], b_##S[N], c_##S[N]; \
    static void run_##S(void) { \
        int i; uint64_t sum = 0; T mx, mn; \
        for (i = 0; i < N; i++) { a_##S[i] = (T)rnd(); b_##S[i] = (T)rnd(); } \
        for (i = 0; i < N; i++) c_##S[i] = a_##S[i] + b_##S[i]; \
        printf(#S " add %016llx\n", (unsigned long long)hash(c_##S, sizeof c_##S)); \
        for (i = 0; i < N; i++) c_##S[i] = a_##S[i] - b_##S[i]; \
        printf(#S " sub %016llx\n", (unsigned long long)hash(c_##S, sizeof c_##S)); \
        for (i = 0; i < N; i++) c_##S[i] = (T)(a_##S[i] * b_##S[i]); \
        printf(#S " mul %016llx\n", (unsigned long long)hash(c_##S, sizeof c_##S)); \
        for (i = 0; i < N; i++) c_##S[i] = (T)((a_##S[i] >> 3) ^ (T)(b_##S[i] << 2) ^ (a_##S[i] & b_##S[i]) ^ (a_##S[i] | 5)); \
        printf(#S " bits %016llx\n", (unsigned long long)hash(c_##S, sizeof c_##S)); \
        for (i = 0; i < N; i++) c_##S[i] = a_##S[i] > b_##S[i] ? a_##S[i] : b_##S[i]; \
        printf(#S " max %016llx\n", (unsigned long long)hash(c_##S, sizeof c_##S)); \
        for (i = 0; i < N; i++) c_##S[i] = a_##S[i] == b_##S[i] || a_##S[i] < 7 ? (T)1 : b_##S[i]; \
        printf(#S " sel %016llx\n", (unsigned long long)hash(c_##S, sizeof c_##S)); \
        mx = a_##S[0]; mn = a_##S[0]; \
        for (i = 0; i < N; i++) { sum += (uint64_t)a_##S[i]; mx = a_##S[i] > mx ? a_##S[i] : mx; mn = a_##S[i] < mn ? a_##S[i] : mn; } \
        printf(#S " reduce %llu %lld %lld\n", (unsigned long long)sum, (long long)mx, (long long)mn); \
        for (i = 0; i < N; i++) c_##S[i] = a_##S[N - 1 - i]; \
        for (i = 0; i < N / 2; i++) c_##S[2 * i] = b_##S[i]; \
        printf(#S " shuffle %016llx\n", (unsigned long long)hash(c_##S, sizeof c_##S)); \
    }

KERNELS(int8_t, i8) KERNELS(uint8_t, u8) KERNELS(int16_t, i16) KERNELS(uint16_t, u16)
KERNELS(int32_t, i32) KERNELS(uint32_t, u32) KERNELS(int64_t, i64) KERNELS(uint64_t, u64)

static float fa[N], fb[N], fc[N];
static double da[N], db[N], dc[N];

static void floats(void)
{
    int i;
    float fs = 0;
    double ds = 0, dm = -INFINITY;
    for (i = 0; i < N; i++) {
        fa[i] = (float)(int32_t)rnd() / 4096.0f;
        fb[i] = (float)(int16_t)rnd() / 7.0f;
        da[i] = (double)(int64_t)rnd() / 1e9;
        db[i] = (double)(uint32_t)rnd() / 3.0;
    }
    for (i = 0; i < N; i++) fc[i] = fa[i] * fb[i] + fa[i] / (fb[i] + 0.25f) - sqrtf(fabsf(fa[i]));
    for (i = 0; i < N; i++) dc[i] = da[i] * db[i] + da[i] / (db[i] + 0.25) - sqrt(fabs(da[i]));
    for (i = 0; i < N; i++) { fs += fc[i]; ds += dc[i]; dm = dc[i] > dm ? dc[i] : dm; }
    printf("float %a %016llx\n", fs, (unsigned long long)hash(fc, sizeof fc));
    printf("double %a %a %016llx\n", ds, dm, (unsigned long long)hash(dc, sizeof dc));
    for (i = 0; i < N; i++) { b_i32[i] = (int32_t)fa[i]; c_i32[i] = (int32_t)lrintf(fb[i]); fc[i] = (float)a_i32[i]; dc[i] = (double)a_u32[i]; }
    printf("convert %016llx %016llx %016llx %016llx\n", (unsigned long long)hash(b_i32, sizeof b_i32),
           (unsigned long long)hash(c_i32, sizeof c_i32), (unsigned long long)hash(fc, sizeof fc),
           (unsigned long long)hash(dc, sizeof dc));
    for (i = 0; i < N; i++) { fc[i] = (float)da[i]; dc[i] = (double)fb[i]; a_u64[i] = (uint64_t)fabs(db[i] * 1e9); da[i] = (double)a_u64[i]; }
    printf("widen %016llx %016llx %016llx %016llx\n", (unsigned long long)hash(fc, sizeof fc),
           (unsigned long long)hash(dc, sizeof dc), (unsigned long long)hash(a_u64, sizeof a_u64),
           (unsigned long long)hash(da, sizeof da));
}

static int cmp(const void *x, const void *y)
{
    double a = *(const double *)x, b = *(const double *)y;
    return (a > b) - (a < b);
}

int main(void)
{
    int i;
    unsigned __int128 w = 1;
    _Atomic long counter = 0;
    _Atomic unsigned __int128 *unused = 0;
    char s[300], t[300];
    (void)unused;
    run_i8(); run_u8(); run_i16(); run_u16(); run_i32(); run_u32(); run_i64(); run_u64();
    floats();
    qsort(dc, N, sizeof *dc, cmp);
    printf("sorted %016llx\n", (unsigned long long)hash(dc, sizeof dc));
    for (i = 0; i < 200; i++) w = w * 6364136223846793005ull + i;
    printf("int128 %016llx %016llx %llu\n", (unsigned long long)(w >> 64), (unsigned long long)w,
           (unsigned long long)(w % 1000000007u));
    for (i = 0; i < 1000; i++) atomic_fetch_add(&counter, i);
    printf("atomic %ld\n", (long)counter);
    printf("builtins %d %d %d %llx\n", __builtin_popcountll(rnd()), __builtin_ctz(64), __builtin_clzll(5),
           (unsigned long long)__builtin_bswap64(0x0123456789abcdefull));
    memset(s, 'x', sizeof s);
    for (i = 0; i < 299; i++) s[i] = (char)('a' + i % 26);
    s[299] = 0;
    for (i = 0; i < 40; i++) {
        strcpy(t, s + i);
        memmove(t + 3, t, 200);
        printf("%zu %d %td;", strlen(t), memcmp(t, s, 100) > 0, strchr(t, 'q') - t);
    }
    printf("\n");
    return 0;
}
