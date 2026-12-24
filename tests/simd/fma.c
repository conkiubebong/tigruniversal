/* FMA and F16C. Every operand form, rounding mode, DAZ and FTZ; flags included. */
#ifndef N
#define N 120
#endif
#include "common.h"

typedef __m128 F;
typedef __m128d D;
typedef __m256 YF;
typedef __m256d YD;

/* Values with exponents near the places where FMA is delicate: cancellation, overflow, underflow. */
static uint32_t fval(void)
{
    static const int E[] = {127, 127, 127, 150, 104, 1, 0, 2, 254, 253, 190, 64, 63, 200, 30};
    uint64_t r = rnd();
    if (r % 9 == 0) return F32[rnd() % COUNT(F32)];
    int e = E[(r >> 8) % COUNT(E)] + (int)((r >> 16) % 3) - 1;
    if (e < 0) e = 0;
    if (e > 254) e = 254;
    uint32_t m = (r >> 24) & 0x7fffff;
    if ((r >> 4) % 3 == 0) m &= 0x700000;
    if ((r >> 4) % 7 == 0) m = 0x7fffff;
    return (uint32_t)(r >> 63) << 31 | (uint32_t)e << 23 | m;
}

static uint64_t dval(void)
{
    static const int E[] = {1023, 1023, 1023, 1075, 970, 1, 0, 2, 2046, 2045, 1600, 500, 511, 1500, 100};
    uint64_t r = rnd();
    if (r % 9 == 0) return F64[rnd() % COUNT(F64)];
    int e = E[(r >> 8) % COUNT(E)] + (int)((r >> 16) % 3) - 1;
    if (e < 0) e = 0;
    if (e > 2046) e = 2046;
    uint64_t m = rnd() & 0xfffffffffffffull;
    if ((r >> 4) % 3 == 0) m &= 0xf000000000000ull;
    if ((r >> 4) % 7 == 0) m = 0xfffffffffffffull;
    return (r >> 63) << 63 | (uint64_t)e << 52 | m;
}

static W fa[N], fb[N], fc[N], da[N], db[N], dc[N];

static void init_fma(void)
{
    int i, k;
    for (i = 0; i < N; i++) {
        for (k = 0; k < 8; k++) {
            fa[i].d[k] = fval();
            fb[i].d[k] = fval();
            fc[i].d[k] = fval();
        }
        for (k = 0; k < 4; k++) {
            da[i].q[k] = dval();
            db[i].q[k] = dval();
            dc[i].q[k] = dval();
        }
        /* an addend that cancels the product up to its rounding error */
        if (i % 3 == 0)
            for (k = 0; k < 8; k++) {
                float a, b, c;
                memcpy(&a, &fa[i].d[k], 4);
                memcpy(&b, &fb[i].d[k], 4);
                c = -(a * b);
                memcpy(&fc[i].d[k], &c, 4);
                if (k & 1) fc[i].d[k] ^= (uint32_t)(rnd() % 3);
            }
        if (i % 3 == 0)
            for (k = 0; k < 4; k++) {
                double a, b, c;
                memcpy(&a, &da[i].q[k], 8);
                memcpy(&b, &db[i].q[k], 8);
                c = -(a * b);
                memcpy(&dc[i].q[k], &c, 8);
                if (k & 1) dc[i].q[k] ^= rnd() % 3;
            }
    }
    _mm_setcsr(0x1f80);
}

/* One mnemonic: register third operand, then memory third operand with the roles rotated, so every
   position sees every kind of value. */
#define FMA(mn, T, A, B, C) do { \
        unsigned mode_; int i; start(); \
        for (mode_ = 0; mode_ < NMODES; mode_++) for (i = 0; i < N; i++) { \
            T d = *(const T *)&A[i], s = *(const T *)&B[i], t = *(const T *)&C[i]; \
            T d2 = *(const T *)&C[i]; \
            HIDE(d); HIDE(s); HIDE(t); HIDE(d2); \
            _mm_setcsr(MODES[mode_]); \
            __asm__ volatile(mn " %2, %1, %0" : "+x"(d) : "x"(s), "x"(t)); \
            unsigned c1 = _mm_getcsr(); \
            _mm_setcsr(MODES[mode_]); \
            __asm__ volatile(mn " %2, %1, %0" : "+x"(d2) : "x"(t), "m"(*(const T *)&A[(i + 1) % N])); \
            unsigned c2 = _mm_getcsr(); \
            _mm_setcsr(0x1f80); \
            feed(&d, sizeof d); feed(&d2, sizeof d2); feed64((c1 & 63) | (c2 & 63) << 8); \
        } report(mn); \
    } while (0)

#define PACKED(op, form) \
    FMA(op form "ps", F, fa, fb, fc); FMA(op form "pd", D, da, db, dc); \
    do { unsigned mode_; int i; start(); \
        for (mode_ = 0; mode_ < NMODES; mode_++) for (i = 0; i < N; i++) { \
            YF x = *(const YF *)&fa[i], y = *(const YF *)&fb[i], z = *(const YF *)&fc[i]; \
            YD u = *(const YD *)&da[i], v = *(const YD *)&db[i], w = *(const YD *)&dc[i]; \
            HIDE(x); HIDE(y); HIDE(z); HIDE(u); HIDE(v); HIDE(w); \
            _mm_setcsr(MODES[mode_]); \
            __asm__ volatile(op form "ps %2, %1, %0" : "+x"(x) : "x"(y), "x"(z)); \
            __asm__ volatile(op form "pd %2, %1, %0" : "+x"(u) : "x"(v), "m"(*(const YD *)&dc[i])); \
            unsigned c1 = _mm_getcsr(); \
            _mm_setcsr(0x1f80); \
            feed(&x, 32); feed(&u, 32); feed64(c1 & 63); \
        } report(op form " y"); } while (0)

/* The scalar forms read 4 or 8 bytes of a memory operand and keep the rest of the destination. */
#define SCALAR(op, form) FMA(op form "ss", F, fa, fb, fc); FMA(op form "sd", D, da, db, dc)

#define ALL(op) PACKED(op, "132"); PACKED(op, "213"); PACKED(op, "231")
#define ALLS(op) SCALAR(op, "132"); SCALAR(op, "213"); SCALAR(op, "231")

__attribute__((noinline)) static void fma1(void) { ALL("vfmadd"); ALLS("vfmadd"); }
__attribute__((noinline)) static void fma2(void) { ALL("vfmsub"); ALLS("vfmsub"); }
__attribute__((noinline)) static void fma3(void) { ALL("vfnmadd"); ALLS("vfnmadd"); }
__attribute__((noinline)) static void fma4(void) { ALL("vfnmsub"); ALLS("vfnmsub"); }
__attribute__((noinline)) static void fma5(void) { ALL("vfmaddsub"); ALL("vfmsubadd"); }

/* A float in or near the half-precision range. */
static uint32_t hval(void)
{
    uint64_t r = rnd();
    if (r % 11 == 0) return F32[rnd() % COUNT(F32)];
    int e = (r % 5 == 1) ? 96 + (int)((r >> 8) % 24) : (r % 5 == 2) ? 140 + (int)((r >> 8) % 6)
            : (r % 5 == 3) ? (int)((r >> 8) % 3) : 100 + (int)((r >> 8) % 50);
    uint32_t m = (r >> 24) & 0x7fffff;
    if ((r >> 4) % 2 == 0) m &= 0x7ff000;
    if ((r >> 40) % 5 == 0) m |= 0xfff;
    return (uint32_t)(r >> 63) << 31 | (uint32_t)e << 23 | m;
}

#define PH(imm) do { \
        __m128i r1, r2, mem8; uint64_t mem4; \
        _mm_setcsr(MODES[mode_]); \
        __asm__ volatile("vcvtps2ph $" #imm ", %1, %0" : "=x"(r1) : "x"(x)); \
        unsigned c1 = _mm_getcsr(); \
        _mm_setcsr(MODES[mode_]); \
        __asm__ volatile("vcvtps2ph $" #imm ", %1, %0" : "=x"(r2) : "x"(y)); \
        unsigned c2 = _mm_getcsr(); \
        __asm__ volatile("vcvtps2ph $" #imm ", %1, %0" : "=m"(mem8) : "x"(y)); \
        __asm__ volatile("vcvtps2ph $" #imm ", %1, %0" : "=m"(mem4) : "x"(x)); \
        _mm_setcsr(0x1f80); \
        feed(&r1, 16); feed(&r2, 16); feed(&mem8, 16); feed64(mem4); \
        feed64((c1 & 63) | (c2 & 63) << 8); \
    } while (0)

__attribute__((noinline)) static void f16c(void)
{
    unsigned mode_;
    int i, k;
    start();
    for (mode_ = 0; mode_ < NMODES; mode_++) for (i = 0; i < 4 * N; i++) {
        uint32_t in[8];
        YF y;
        F x;
        /* one interesting lane at a time keeps the flags attributable */
        for (k = 0; k < 8; k++) in[k] = (i % 2 == 0 || k == i % 8) ? hval() : 0x3f800000;
        memcpy(&y, in, 32);
        memcpy(&x, in, 16);
        if (i % 2) x = _mm_set1_ps(*(float *)&in[i % 8]);
        HIDE(x); HIDE(y);
        PH(0); PH(1); PH(2); PH(3); PH(4);
    }
    report("vcvtps2ph");
    start();
    for (mode_ = 0; mode_ < NMODES; mode_++) for (i = 0; i < 65536; i += 8) {
        uint16_t h[8];
        __m128i x;
        YF r1;
        F r2, r3;
        for (k = 0; k < 8; k++) h[k] = (uint16_t)(i + k);
        memcpy(&x, h, 16);
        HIDE(x);
        _mm_setcsr(MODES[mode_]);
        __asm__ volatile("vcvtph2ps %1, %0" : "=x"(r1) : "x"(x));
        __asm__ volatile("vcvtph2ps %1, %0" : "=x"(r2) : "m"(h[4]));
        __asm__ volatile("vcvtph2ps %1, %0" : "=x"(r3) : "x"(x));
        unsigned c1 = _mm_getcsr();
        _mm_setcsr(0x1f80);
        feed(&r1, 32); feed(&r2, 16); feed(&r3, 16); feed64(c1 & 63);
    }
    report("vcvtph2ps");
}

int main(void)
{
    init_pool();
    init_fma();
    fma1();
    fma2();
    fma3();
    fma4();
    fma5();
    f16c();
    return 0;
}
