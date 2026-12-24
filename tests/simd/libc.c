/* A whole program as a compiler emits it for x86-64-v3, statically linked with glibc: glibc then
   picks its AVX2/EVEX-free string and memory routines and FMA math at start-up, and the loops below
   are auto-vectorised. */
#define _GNU_SOURCE
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static uint64_t seed = 0x2545f4914f6cdd1dull;
static uint64_t rnd(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

static uint64_t hash = 1469598103934665603ull;
static void feed(const void *p, size_t n)
{
    const uint8_t *b = p;
    while (n--) hash = (hash ^ *b++) * 1099511628211ull;
}
static void report(const char *name)
{
    printf("%-10s %016llx\n", name, (unsigned long long)hash);
    hash = 1469598103934665603ull;
}

#define SZ 6000

__attribute__((noinline)) static void strings(void)
{
    static char a[SZ + 64], b[SZ + 64];
    static wchar_t wa[600], wb[600];
    int i, k;
    for (i = 0; i < 1500; i++) {
        int off = i % 33, off2 = (i * 7) % 29;
        int len = (i % 3 == 0) ? (int)(rnd() % 40) : (i % 3 == 1) ? (int)(rnd() % 300) : (int)(rnd() % 5000);
        for (k = 0; k < len + 4; k++) a[off + k] = (char)('a' + rnd() % 5);
        a[off + len] = 0;
        strcpy(b + off2, a + off);
        if (len && i % 2) b[off2 + rnd() % len] = 'z';
        long long r[14];
        r[0] = (long long)strlen(a + off);
        r[1] = strcmp(a + off, b + off2) > 0 ? 1 : strcmp(a + off, b + off2) < 0 ? -1 : 0;
        r[2] = strncmp(a + off, b + off2, len / 2) > 0;
        r[3] = memcmp(a + off, b + off2, len) > 0;
        char *p = strchr(a + off, 'c'); r[4] = p ? p - a : -1;
        p = strrchr(a + off, 'd'); r[5] = p ? p - a : -1;
        p = memchr(a + off, 'e', len); r[6] = p ? p - a : -1;
        p = strstr(a + off, "abca"); r[7] = p ? p - a : -1;
        r[8] = (long long)strnlen(a + off, len / 3);
        r[9] = (long long)strspn(a + off, "abcd");
        r[10] = (long long)strcspn(a + off, "de");
        p = strpbrk(a + off, "ez"); r[11] = p ? p - a : -1;
        p = memrchr(a + off, 'a', len); r[12] = p ? p - a : -1;
        p = stpcpy(b + off2, a + off); r[13] = p - b;
        memmove(a + off + i % 9, a + off, len);
        memmove(a + off, a + off + i % 13, len);
        memset(b + off2 + len / 2, (int)(i % 100), len / 4);
        feed(r, sizeof r);
        feed(a + off, len);
        feed(b + off2, len);
        strncpy(b, a + off, 50);
        feed(b, 50);
    }
    for (i = 0; i < 300; i++) {
        int len = (int)(rnd() % 500);
        for (k = 0; k < len; k++) wa[k] = L'a' + rnd() % 4;
        wa[len] = 0;
        wcscpy(wb, wa);
        if (len && i % 2) wb[rnd() % len] = L'q';
        long long r[4];
        r[0] = (long long)wcslen(wa);
        r[1] = wcscmp(wa, wb) > 0 ? 1 : wcscmp(wa, wb) < 0 ? -1 : 0;
        wchar_t *p = wcschr(wa, L'c'); r[2] = p ? p - wa : -1;
        p = wmemchr(wa, L'd', len); r[3] = p ? p - wa : -1;
        feed(r, sizeof r);
    }
    report("strings");
}

__attribute__((noinline)) static void loops(void)
{
    static float x[4096], y[4096], z[4096];
    static double u[4096], v[4096];
    static int32_t n[4096], m[4096];
    static uint8_t bytes[4096];
    int i, k;
    for (i = 0; i < 4096; i++) {
        x[i] = (float)((int)(rnd() % 2001) - 1000) / 7.0f;
        y[i] = (float)((int)(rnd() % 2001) - 1000) / 11.0f;
        u[i] = (double)(rnd() % 100000) / 13.0;
        n[i] = (int32_t)rnd() >> 8;
        bytes[i] = (uint8_t)rnd();
    }
    for (k = 0; k < 40; k++) {
        float fsum = 0;
        double dsum = 0;
        int32_t isum = 0, imax = INT32_MIN;
        uint64_t bits = 0;
        unsigned count = 0;
        for (i = 0; i < 4096; i++) z[i] = x[i] * y[i] + x[i] - (float)k;
        for (i = 0; i < 4096; i++) v[i] = u[i] * u[i] - 3.5 * u[i] + sqrt(u[i] + k);
        for (i = 0; i < 4096; i++) m[i] = (n[i] * 3 + k) ^ (n[i] >> (i & 7));
        for (i = 0; i < 4096; i++) { isum += m[i]; if (m[i] > imax) imax = m[i]; }
        for (i = 0; i < 4096; i++) count += bytes[i] > (uint8_t)(k * 5);
        for (i = 0; i < 4096; i++) bits += __builtin_popcountll((uint64_t)m[i]) + __builtin_ctz(m[i] | 0x40000000)
                                           + __builtin_clz(m[i] | 1);
        for (i = 0; i < 4096; i++) fsum += z[i];
        for (i = 0; i < 4096; i += 4) dsum += fma(v[i], 0.5, v[i + 1]) + fmaf(z[i], z[i + 1], z[i + 2]);
        for (i = 0; i < 4096; i++) bytes[i] = (uint8_t)((bytes[i] + m[i]) >> 1);
        feed(&fsum, 4); feed(&dsum, 8); feed(&isum, 4); feed(&imax, 4); feed(&bits, 8); feed(&count, 4);
    }
    feed(z, sizeof z); feed(v, sizeof v); feed(m, sizeof m); feed(bytes, sizeof bytes);
    report("loops");
}

__attribute__((noinline)) static void math(void)
{
    int i;
    for (i = 0; i < 3000; i++) {
        double a = (double)(int)(rnd() % 200001 - 100000) / 997.0, b = (double)(rnd() % 10000 + 1) / 331.0;
        double r[12] = {sin(a), cos(a), exp(a / 20), log(b), pow(b, a / 40), atan2(a, b), tanh(a / 9), cbrt(a),
                        floor(a), rint(a), trunc(a), nearbyint(a)};
        float f[6] = {sinf((float)a), expf((float)a / 20), logf((float)b), powf((float)b, (float)a / 40),
                      ceilf((float)a), roundf((float)a)};
        long double l = sqrtl((long double)b) + (long double)a;
        long long t = (long long)l + llrint(a) + lround(b);
        feed(r, sizeof r);
        feed(f, sizeof f);
        feed(&t, 8);
    }
    report("math");
}

static int cmp_u32(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

static void *sorter(void *arg)
{
    uint32_t *p = malloc(50000 * 4);
    uint64_t s = (uint64_t)(uintptr_t)arg;
    int i;
    for (i = 0; i < 50000; i++) {
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        p[i] = (uint32_t)(s >> 32);
    }
    qsort(p, 50000, 4, cmp_u32);
    return p;
}

__attribute__((noinline)) static void threads(void)
{
    pthread_t t[4];
    long i;
    for (i = 0; i < 4; i++) pthread_create(&t[i], 0, sorter, (void *)(i + 1));
    for (i = 0; i < 4; i++) {
        void *p;
        pthread_join(t[i], &p);
        feed(p, 50000 * 4);
        free(p);
    }
    report("threads");
}

int main(void)
{
    char text[200];
    double third = 1.0 / 3;
    strings();
    loops();
    math();
    threads();
    snprintf(text, sizeof text, "%.17g %a %Lf %10.4e %d", third, third, (long double)third, 6.02e23, -42);
    puts(text);
    printf("%.6f %g %s\n", strtod("3.25e2", 0), strtof("-1.5", 0), __builtin_cpu_supports("avx2") ? "avx2" : "no-avx2");
    return 0;
}
