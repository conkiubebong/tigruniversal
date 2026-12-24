/* SSE3, SSSE3, SSE4.1, SSE4.2 and POPCNT. Build with -msse4.2 -mpopcnt for the legacy encodings and
   with -mavx2 for the VEX ones. */
#ifndef N
#define N 160
#endif
#include "common.h"

typedef __m128i I;
typedef __m128 F;
typedef __m128d D;

#define ALIGNR0(a, b) _mm_alignr_epi8(a, b, 0)
#define ALIGNR5(a, b) _mm_alignr_epi8(a, b, 5)
#define ALIGNR16(a, b) _mm_alignr_epi8(a, b, 16)
#define ALIGNR23(a, b) _mm_alignr_epi8(a, b, 23)
#define ALIGNR33(a, b) _mm_alignr_epi8(a, b, 33)
#define BLENDW(a, b) _mm_blend_epi16(a, b, 0xa6)
#define BLENDPS(a, b) _mm_blend_ps(a, b, 0x6)
#define BLENDPD(a, b) _mm_blend_pd(a, b, 0x1)
#define MPSAD0(a, b) _mm_mpsadbw_epu8(a, b, 0)
#define MPSAD3(a, b) _mm_mpsadbw_epu8(a, b, 3)
#define MPSAD5(a, b) _mm_mpsadbw_epu8(a, b, 5)
#define MPSAD6(a, b) _mm_mpsadbw_epu8(a, b, 6)
#define TESTZ(a, b) _mm_testz_si128(a, b)
#define TESTC(a, b) _mm_testc_si128(a, b)
#define TESTNZC(a, b) _mm_testnzc_si128(a, b)
#define INS8(a, b) _mm_insert_epi8(a, _mm_cvtsi128_si32(b), 13)
#define INS32(a, b) _mm_insert_epi32(a, _mm_cvtsi128_si32(b), 2)
#define INS64(a, b) _mm_insert_epi64(a, _mm_cvtsi128_si64(b), 1)
#define INSPS1(a, b) _mm_insert_ps(a, b, 0x9c)
#define INSPS2(a, b) _mm_insert_ps(a, b, 0x40)
#define EXT8(a) _mm_extract_epi8(a, 9)
#define EXT16(a) _mm_extract_epi16(a, 5)
#define EXT32(a) _mm_extract_epi32(a, 3)
#define EXT64(a) _mm_extract_epi64(a, 1)
#define EXTPS(a) _mm_extract_ps(a, 2)
#define DPPS_FF(a, b) _mm_dp_ps(a, b, 0xff)
#define DPPS_71(a, b) _mm_dp_ps(a, b, 0x71)
#define DPPS_A5(a, b) _mm_dp_ps(a, b, 0xa5)
#define DPPD_33(a, b) _mm_dp_pd(a, b, 0x33)
#define DPPD_21(a, b) _mm_dp_pd(a, b, 0x21)
#define RPS0(a) _mm_round_ps(a, 0)
#define RPS1(a) _mm_round_ps(a, 1)
#define RPS2(a) _mm_round_ps(a, 2)
#define RPS3(a) _mm_round_ps(a, 3)
#define RPS4(a) _mm_round_ps(a, 4)
#define RPS8(a) _mm_round_ps(a, 8)
#define RPD4(a) _mm_round_pd(a, 4)
#define RPD9(a) _mm_round_pd(a, 9)
#define RPDB(a) _mm_round_pd(a, 11)
#define RSS(a, b) _mm_round_ss(a, b, 4)
#define RSS8(a, b) _mm_round_ss(a, b, 10)
#define RSD(a, b) _mm_round_sd(a, b, 4)
#define RSD1(a, b) _mm_round_sd(a, b, 1)

/* PCMPxSTRx: every imm8 value, the second operand from a register and from memory. */
#define STR(imm) do { \
        I r1 = _mm_cmpistrm(a, b, imm), r2 = _mm_cmpestrm(a, la, *PC(I), lb, imm); \
        feed(&r1, 16); feed(&r2, 16); \
        feed64((uint64_t)_mm_cmpistri(a, b, imm) | (uint64_t)_mm_cmpistrc(a, b, imm) << 8 \
             | (uint64_t)_mm_cmpistro(a, b, imm) << 9 | (uint64_t)_mm_cmpistrs(a, b, imm) << 10 \
             | (uint64_t)_mm_cmpistrz(a, b, imm) << 11 | (uint64_t)_mm_cmpistra(a, b, imm) << 12); \
        feed64((uint64_t)_mm_cmpestri(a, la, *PC(I), lb, imm) | (uint64_t)_mm_cmpestrc(a, la, b, lb, imm) << 8 \
             | (uint64_t)_mm_cmpestro(a, la, b, lb, imm) << 9 | (uint64_t)_mm_cmpestrs(a, la, b, lb, imm) << 10 \
             | (uint64_t)_mm_cmpestrz(a, la, b, lb, imm) << 11); \
    } while (0)
#define STR4(b0) STR(b0); STR(b0 + 1); STR(b0 + 2); STR(b0 + 3)
#define STR16(b0) STR4(b0); STR4(b0 + 4); STR4(b0 + 8); STR4(b0 + 12)

__attribute__((noinline)) static void strings(void)
{
    int i;
    start();
    for (i = 0; i < N; i++) {
        I a = *PA(I), b = *PB(I);
        if (i % 3 == 0) { a = _mm_loadu_si128((const I *)&pool[7 * (i % 70) + 3].b[i % 9]); }
        if (i % 5 == 0) { b = *(const I *)&pool[7 * (i % 70) + 3]; }
        int la = (int)(rnd() % 41) - 20, lb = (i % 17) ? (int)(rnd() % 41) - 20 : (int)rnd();
        HIDE(a); HIDE(b);
        switch (i & 7) {
        case 0: STR16(0); STR16(64); break;
        case 1: STR16(16); STR16(80); break;
        case 2: STR16(32); STR16(96); break;
        case 3: STR16(48); STR16(112); break;
        case 4: STR16(0); STR16(48); break;
        case 5: STR16(64); STR16(112); break;
        case 6: STR16(16); STR16(32); break;
        default: STR16(80); STR16(96); break;
        }
    }
    report("pcmpxstrx");
}

__attribute__((noinline)) static void scalar(void)
{
    int i;
    start();
    for (i = 0; i < 4 * N; i++) {
        uint64_t x = pool[i % NP].q[i % 4], y = pool[(i * 3) % NP].q[(i / 2) % 4];
        feed64(_popcnt64(x));
        feed64(_popcnt32((uint32_t)x));
        feed64(__builtin_popcount((uint16_t)y));
        feed64(_mm_crc32_u8((uint32_t)x, (uint8_t)y));
        feed64(_mm_crc32_u16((uint32_t)x, (uint16_t)y));
        feed64(_mm_crc32_u32((uint32_t)x, (uint32_t)y));
        feed64(_mm_crc32_u64(x, y));
        feed64(_mm_crc32_u64(x, pool[(i * 5) % NP].q[1]));
        feed64(_mm_crc32_u8((uint32_t)y, pool[(i * 5) % NP].b[3]));
        uint32_t f;
        uint64_t r;
        __asm__("popcntq %2, %0; pushfq; popq %q1" : "=r"(r), "=r"(f) : "rm"(y) : "cc");
        feed64(r); feed64(f & 0x8d5);
    }
    report("popcnt crc32");
}

__attribute__((noinline)) static void fisttp(void)
{
    int i;
    start();
    for (i = 0; i < 4 * N; i++) {
        double x;
        memcpy(&x, &pool[i % NP].q[i % 4], 8);
        if (i % 3 == 0) x = (double)(int64_t)(rnd() % 200000) / 7.0 - 14000.0;
        short s; int w; long long q;
        __asm__ volatile("fnclex; fldl %1; fisttps %0" : "=m"(s) : "m"(x));
        __asm__ volatile("fldl %1; fisttpl %0" : "=m"(w) : "m"(x));
        __asm__ volatile("fldl %1; fisttpll %0" : "=m"(q) : "m"(x));
        unsigned short sw;
        __asm__ volatile("fnstsw %0" : "=a"(sw));
        feed64((uint16_t)s); feed64((uint32_t)w); feed64((uint64_t)q); feed64(sw & 0x23f);
    }
    report("fisttp");
}

int main(void)
{
    init_pool();

    /* SSE3 */
    FOP2("addsubps", F, F, _mm_addsub_ps);
    FOP2("addsubpd", D, D, _mm_addsub_pd);
    FOP2("haddps", F, F, _mm_hadd_ps);
    FOP2("haddpd", D, D, _mm_hadd_pd);
    FOP2("hsubps", F, F, _mm_hsub_ps);
    FOP2("hsubpd", D, D, _mm_hsub_pd);
    OP1("movshdup", F, _mm_movehdup_ps);
    OP1("movsldup", F, _mm_moveldup_ps);
    OP1("movddup", D, _mm_movedup_pd);
    { int i; start();
      for (i = 0; i < N; i++) {
          I r = _mm_lddqu_si128((const I *)&pool[i % NP].b[i % 16]); feed(&r, 16);
          D m = _mm_loaddup_pd((const double *)&pool[i % NP].b[i % 24]); feed(&m, 16);
      }
      report("lddqu loaddup"); }
    fisttp();

    /* SSSE3 */
    OP2("pshufb", I, _mm_shuffle_epi8);
    OP2("phaddw", I, _mm_hadd_epi16);
    OP2("phaddd", I, _mm_hadd_epi32);
    OP2("phaddsw", I, _mm_hadds_epi16);
    OP2("phsubw", I, _mm_hsub_epi16);
    OP2("phsubd", I, _mm_hsub_epi32);
    OP2("phsubsw", I, _mm_hsubs_epi16);
    OP2("pmaddubsw", I, _mm_maddubs_epi16);
    OP2("pmulhrsw", I, _mm_mulhrs_epi16);
    OP2("psignb", I, _mm_sign_epi8);
    OP2("psignw", I, _mm_sign_epi16);
    OP2("psignd", I, _mm_sign_epi32);
    OP1("pabsb", I, _mm_abs_epi8);
    OP1("pabsw", I, _mm_abs_epi16);
    OP1("pabsd", I, _mm_abs_epi32);
    OP2("palignr0", I, ALIGNR0);
    OP2("palignr5", I, ALIGNR5);
    OP2("palignr16", I, ALIGNR16);
    OP2("palignr23", I, ALIGNR23);
    OP2("palignr33", I, ALIGNR33);
#define M(x) (*(const __m64 *)&(x))
    { int i; start();
      for (i = 0; i < N; i++) {
          __m64 a = M(pool[i % NP]), b = M(pool[(i * 7 + 3) % NP]), r[18];
          const __m64 *pm = (const __m64 *)&pool[(i * 13 + 5) % NP];
          r[0] = _mm_shuffle_pi8(a, b); r[1] = _mm_hadd_pi16(a, *pm); r[2] = _mm_hadd_pi32(a, b);
          r[3] = _mm_hadds_pi16(a, b); r[4] = _mm_hsub_pi16(a, b); r[5] = _mm_hsub_pi32(a, *pm);
          r[6] = _mm_hsubs_pi16(a, b); r[7] = _mm_maddubs_pi16(a, *pm); r[8] = _mm_mulhrs_pi16(a, b);
          r[9] = _mm_sign_pi8(a, b); r[10] = _mm_sign_pi16(a, *pm); r[11] = _mm_sign_pi32(a, b);
          r[12] = _mm_abs_pi8(b); r[13] = _mm_abs_pi16(*pm); r[14] = _mm_abs_pi32(b);
          r[15] = _mm_alignr_pi8(a, b, 3); r[16] = _mm_alignr_pi8(a, *pm, 11); r[17] = _mm_shuffle_pi8(a, *pm);
          feed(r, sizeof r);
          _mm_empty();
      }
      report("ssse3 mmx"); }

    /* SSE4.1 integer */
    OP2("pblendw", I, BLENDW);
    OP2("blendps", F, BLENDPS);
    OP2("blendpd", D, BLENDPD);
    OP3("pblendvb", I, _mm_blendv_epi8);
    OP3("blendvps", F, _mm_blendv_ps);
    OP3("blendvpd", D, _mm_blendv_pd);
    OP2("packusdw", I, _mm_packus_epi32);
    OP2("pcmpeqq", I, _mm_cmpeq_epi64);
    OP2("pcmpgtq", I, _mm_cmpgt_epi64);
    OP2("pmaxsb", I, _mm_max_epi8);
    OP2("pmaxsd", I, _mm_max_epi32);
    OP2("pmaxuw", I, _mm_max_epu16);
    OP2("pmaxud", I, _mm_max_epu32);
    OP2("pminsb", I, _mm_min_epi8);
    OP2("pminsd", I, _mm_min_epi32);
    OP2("pminuw", I, _mm_min_epu16);
    OP2("pminud", I, _mm_min_epu32);
    OP2("pmuldq", I, _mm_mul_epi32);
    OP2("pmulld", I, _mm_mullo_epi32);
    OP1("pmovsxbw", I, _mm_cvtepi8_epi16);
    OP1("pmovsxbd", I, _mm_cvtepi8_epi32);
    OP1("pmovsxbq", I, _mm_cvtepi8_epi64);
    OP1("pmovsxwd", I, _mm_cvtepi16_epi32);
    OP1("pmovsxwq", I, _mm_cvtepi16_epi64);
    OP1("pmovsxdq", I, _mm_cvtepi32_epi64);
    OP1("pmovzxbw", I, _mm_cvtepu8_epi16);
    OP1("pmovzxbd", I, _mm_cvtepu8_epi32);
    OP1("pmovzxbq", I, _mm_cvtepu8_epi64);
    OP1("pmovzxwd", I, _mm_cvtepu16_epi32);
    OP1("pmovzxwq", I, _mm_cvtepu16_epi64);
    OP1("pmovzxdq", I, _mm_cvtepu32_epi64);
    OP1("phminposuw", I, _mm_minpos_epu16);
    OP2("mpsadbw0", I, MPSAD0);
    OP2("mpsadbw3", I, MPSAD3);
    OP2("mpsadbw5", I, MPSAD5);
    OP2("mpsadbw6", I, MPSAD6);
    OP2("ptestz", I, TESTZ);
    OP2("ptestc", I, TESTC);
    OP2("ptestnzc", I, TESTNZC);
    OP2("pinsrb", I, INS8);
    OP2("pinsrd", I, INS32);
    OP2("pinsrq", I, INS64);
    OP2("insertps9c", F, INSPS1);
    OP2("insertps40", F, INSPS2);
    OP1("pextrb", I, EXT8);
    OP1("pextrw", I, EXT16);
    OP1("pextrd", I, EXT32);
    OP1("pextrq", I, EXT64);
    OP1("extractps", F, EXTPS);
    { int i; start();
      for (i = 0; i < N; i++) {
          W t = pool[i % NP];
          I a = *PB(I);
          *(int *)&t.b[1] = _mm_extract_ps(_mm_castsi128_ps(a), 1);
          _mm_extract_epi8(a, 3);
          __asm__ volatile("pextrb $7, %1, %0" : "=m"(t.b[7]) : "x"(a));
          __asm__ volatile("pextrw $3, %1, %0" : "=m"(t.b[9]) : "x"(a));
          __asm__ volatile("pextrd $1, %1, %0" : "=m"(t.b[11]) : "x"(a));
          __asm__ volatile("pextrq $0, %1, %0" : "=m"(t.b[17]) : "x"(a));
          __asm__ volatile("pinsrb $2, %1, %0" : "+x"(a) : "m"(t.b[5]));
          __asm__ volatile("pinsrd $0, %1, %0" : "+x"(a) : "m"(t.b[3]));
          __asm__ volatile("pinsrq $1, %1, %0" : "+x"(a) : "m"(t.b[13]));
          I z = _mm_stream_load_si128((I *)&pool[(i * 3) % NP]);
          feed(&t, 32); feed(&a, 16); feed(&z, 16);
      }
      report("pextr pinsr memory"); }

    /* SSE4.1 floating point */
    FOP1("roundps near", F, F, RPS0);
    FOP1("roundps down", F, F, RPS1);
    FOP1("roundps up", F, F, RPS2);
    FOP1("roundps zero", F, F, RPS3);
    FOP1("roundps mxcsr", F, F, RPS4);
    FOP1("roundps quiet", F, F, RPS8);
    FOP1("roundpd mxcsr", D, D, RPD4);
    FOP1("roundpd down q", D, D, RPD9);
    FOP1("roundpd zero q", D, D, RPDB);
    FOP2("roundss", F, F, RSS);
    FOP2("roundss up q", F, F, RSS8);
    FOP2("roundsd", D, D, RSD);
    FOP2("roundsd down", D, D, RSD1);
    FOP2("dpps ff", F, F, DPPS_FF);
    FOP2("dpps 71", F, F, DPPS_71);
    FOP2("dpps a5", F, F, DPPS_A5);
    FOP2("dppd 33", D, D, DPPD_33);
    FOP2("dppd 21", D, D, DPPD_21);

    /* SSE4.2 and POPCNT */
    strings();
    scalar();
    return 0;
}
