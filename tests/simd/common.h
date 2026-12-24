/* Shared by the x86-64-v2/v3 differential guests. Every line a program prints must be identical
   natively and under TigrUniversal: a hash of the results (and, for FP, of the MXCSR flags) of one
   instruction form over fixed pseudo-random inputs. */
#include <immintrin.h>
#include <x86intrin.h>
#include "../fp/fpcommon.h"

#define CVTSS2SD(a, b) _mm_cvtss_sd(a, _mm_castpd_ps(b))
#define CVTSD2SS(a, b) _mm_cvtsd_ss(a, _mm_castps_pd(b))

#define NP 512
typedef union { V v[2]; uint8_t b[32]; uint32_t d[8]; uint64_t q[4]; } __attribute__((aligned(32))) W;
static W pool[NP + 4];

/* A mix of special FP values, small integers, a small byte alphabet (for the string instructions)
   and random bits. */
static void init_pool(void)
{
    int i, k;
    for (i = 0; i < NP + 4; i++) {
        pool[i].v[0] = input((int)(rnd() % 5));
        pool[i].v[1] = input((int)(rnd() % 5));
        if (i % 7 == 3) {
            for (k = 0; k < 32; k++) {
                static const uint8_t S[] = {0, 'a', 'b', 'c', 'a', 'b', 0x80, 0xff, 'd', 'a'};
                pool[i].b[k] = S[rnd() % sizeof S];
                if (i % 2 && (k & 1)) pool[i].b[k] = 0;
            }
        }
        if (i % 11 == 5)
            for (k = 0; k < 8; k++) pool[i].d[k] = (uint32_t)(rnd() % 40);
    }
}

#define PA(T) ((const T *)&pool[i % NP])
#define PB(T) ((const T *)&pool[(i * 7 + 3 + i / NP) % NP])
#define PC(T) ((const T *)&pool[(i * 13 + 5) % NP])
#define HIDE(x) __asm__ volatile("" : "+x"(x))

/* One operand, then two: the second operand once from a register and once from memory. */
#define OP1(name, T, FN) do { int i; start(); \
    for (i = 0; i < N; i++) { \
        T a = *PA(T); HIDE(a); \
        __typeof__(FN(a)) r1 = FN(a); feed(&r1, sizeof r1); \
        __typeof__(FN(a)) r2 = FN(*PB(T)); feed(&r2, sizeof r2); \
    } report(name); } while (0)

#define OP2(name, T, FN) do { int i; start(); \
    for (i = 0; i < N; i++) { \
        T a = *PA(T), b = *PB(T); HIDE(a); HIDE(b); \
        __typeof__(FN(a, b)) r1 = FN(a, b); feed(&r1, sizeof r1); \
        __typeof__(FN(a, b)) r2 = FN(a, *PC(T)); feed(&r2, sizeof r2); \
    } report(name); } while (0)

#define OP3(name, T, FN) do { int i; start(); \
    for (i = 0; i < N; i++) { \
        T a = *PA(T), b = *PB(T), c = *PC(T); HIDE(a); HIDE(b); HIDE(c); \
        __typeof__(FN(a, b, c)) r1 = FN(a, b, c); feed(&r1, sizeof r1); \
        __typeof__(FN(a, b, c)) r2 = FN(a, b, *PA(T)); feed(&r2, sizeof r2); \
    } report(name); } while (0)

/* FP forms, over every rounding mode, DAZ and FTZ; the flags of each operation are hashed. */
static const unsigned MODES[] = {0x1f80, 0x3f80, 0x5f80, 0x7f80, 0x1fc0, 0x9f80, 0x9fc0};
#define NMODES (sizeof MODES / sizeof MODES[0])

#define FLAGGED(T, expr) do { \
        volatile T out_; T r_; \
        _mm_setcsr(MODES[mode_]); \
        out_ = (expr); \
        unsigned csr_ = _mm_getcsr(); \
        _mm_setcsr(0x1f80); \
        r_ = out_; feed(&r_, sizeof r_); feed64(csr_ & 63); \
    } while (0)

#define FOP1(name, T, RT, FN) do { unsigned mode_; int i; start(); \
    for (mode_ = 0; mode_ < NMODES; mode_++) for (i = 0; i < N / 4; i++) { \
        T a = *PA(T); HIDE(a); \
        FLAGGED(RT, FN(a)); \
        FLAGGED(RT, FN(*PB(T))); \
    } report(name); } while (0)

#define FOP2(name, T, RT, FN) do { unsigned mode_; int i; start(); \
    for (mode_ = 0; mode_ < NMODES; mode_++) for (i = 0; i < N / 4; i++) { \
        T a = *PA(T), b = *PB(T); HIDE(a); HIDE(b); \
        FLAGGED(RT, FN(a, b)); \
        FLAGGED(RT, FN(a, *PC(T))); \
    } report(name); } while (0)

#define FOP3(name, T, RT, FN) do { unsigned mode_; int i; start(); \
    for (mode_ = 0; mode_ < NMODES; mode_++) for (i = 0; i < N / 4; i++) { \
        T a = *PA(T), b = *PB(T), c = *PC(T); HIDE(a); HIDE(b); HIDE(c); \
        FLAGGED(RT, FN(a, b, c)); \
        FLAGGED(RT, FN(a, b, *PA(T))); \
    } report(name); } while (0)
