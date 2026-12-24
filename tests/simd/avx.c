/* AVX and AVX2. */
#ifndef N
#define N 160
#endif
#include <sys/mman.h>
#include <signal.h>
#include <setjmp.h>
#include <stdlib.h>
#include "common.h"

typedef __m128i I;
typedef __m128 F;
typedef __m128d D;
typedef __m256i Y;
typedef __m256 YF;
typedef __m256d YD;

#define I2(n, f) OP2(#n " x", I, _mm_##f); OP2(#n " y", Y, _mm256_##f)
#define I1(n, f) OP1(#n " x", I, _mm_##f); OP1(#n " y", Y, _mm256_##f)
#define PS2(n, f) FOP2(#n "ps x", F, F, _mm_##f##_ps); FOP2(#n "ps y", YF, YF, _mm256_##f##_ps)
#define PD2(n, f) FOP2(#n "pd x", D, D, _mm_##f##_pd); FOP2(#n "pd y", YD, YD, _mm256_##f##_pd)
#define SS2(n, f) FOP2(#n "ss", F, F, _mm_##f##_ss); FOP2(#n "sd", D, D, _mm_##f##_sd)

__attribute__((noinline)) static void float_arithmetic(void)
{
    PS2(add, add); PD2(add, add); SS2(add, add);
    PS2(mul, mul); PD2(mul, mul); SS2(mul, mul);
    PS2(sub, sub); PD2(sub, sub); SS2(sub, sub);
    PS2(div, div); PD2(div, div); SS2(div, div);
    PS2(min, min); PD2(min, min); SS2(min, min);
    PS2(max, max); PD2(max, max); SS2(max, max);
    PS2(hadd, hadd); PD2(hadd, hadd);
    PS2(hsub, hsub); PD2(hsub, hsub);
    PS2(addsub, addsub); PD2(addsub, addsub);
    FOP1("sqrtps x", F, F, _mm_sqrt_ps); FOP1("sqrtps y", YF, YF, _mm256_sqrt_ps);
    FOP1("sqrtpd x", D, D, _mm_sqrt_pd); FOP1("sqrtpd y", YD, YD, _mm256_sqrt_pd);
    FOP1("sqrtss", F, F, _mm_sqrt_ss); FOP2("sqrtsd", D, D, _mm_sqrt_sd);
    FOP1("rcpps y", YF, YF, _mm256_rcp_ps); FOP1("rsqrtps y", YF, YF, _mm256_rsqrt_ps);
    FOP1("rcpps x", F, F, _mm_rcp_ps); FOP1("rsqrtss", F, F, _mm_rsqrt_ss);
#define DP(a, b) _mm256_dp_ps(a, b, 0xb7)
#define DPX(a, b) _mm_dp_ps(a, b, 0x7e)
#define DPPDX(a, b) _mm_dp_pd(a, b, 0x31)
    FOP2("dpps y", YF, YF, DP); FOP2("dpps x", F, F, DPX); FOP2("dppd x", D, D, DPPDX);
#define ROUND_PS(a) _mm256_round_ps(a, 4)
#define ROUND_PD(a) _mm256_round_pd(a, 1)
#define FLOOR_PS(a) _mm256_floor_ps(a)
#define CEIL_PD(a) _mm256_ceil_pd(a)
    FOP1("roundps y", YF, YF, ROUND_PS); FOP1("roundpd y", YD, YD, ROUND_PD);
    FOP1("floorps y", YF, YF, FLOOR_PS); FOP1("ceilpd y", YD, YD, CEIL_PD);
}

__attribute__((noinline)) static void float_logic(void)
{
    OP2("andps y", YF, _mm256_and_ps); OP2("andnpd y", YD, _mm256_andnot_pd);
    OP2("orps y", YF, _mm256_or_ps); OP2("xorpd y", YD, _mm256_xor_pd);
    OP2("andnps x", F, _mm_andnot_ps); OP2("orpd x", D, _mm_or_pd);
    OP2("unpcklps y", YF, _mm256_unpacklo_ps); OP2("unpckhps y", YF, _mm256_unpackhi_ps);
    OP2("unpcklpd y", YD, _mm256_unpacklo_pd); OP2("unpckhpd y", YD, _mm256_unpackhi_pd);
    OP2("unpcklps x", F, _mm_unpacklo_ps); OP2("unpckhpd x", D, _mm_unpackhi_pd);
#define SHUF_PS(a, b) _mm256_shuffle_ps(a, b, 0x1b)
#define SHUF_PD(a, b) _mm256_shuffle_pd(a, b, 0x6)
#define SHUF_PSX(a, b) _mm_shuffle_ps(a, b, 0x8d)
#define SHUF_PDX(a, b) _mm_shuffle_pd(a, b, 1)
    OP2("shufps y", YF, SHUF_PS); OP2("shufpd y", YD, SHUF_PD);
    OP2("shufps x", F, SHUF_PSX); OP2("shufpd x", D, SHUF_PDX);
#define BL_PS(a, b) _mm256_blend_ps(a, b, 0x5c)
#define BL_PD(a, b) _mm256_blend_pd(a, b, 0x9)
#define BL_D(a, b) _mm256_blend_epi32(a, b, 0xa3)
#define BL_DX(a, b) _mm_blend_epi32(a, b, 0x6)
#define BL_W(a, b) _mm256_blend_epi16(a, b, 0x3a)
    OP2("blendps y", YF, BL_PS); OP2("blendpd y", YD, BL_PD);
    OP2("pblendd y", Y, BL_D); OP2("pblendd x", I, BL_DX); OP2("pblendw y", Y, BL_W);
    OP3("vblendvps y", YF, _mm256_blendv_ps); OP3("vblendvpd y", YD, _mm256_blendv_pd);
    OP3("vpblendvb y", Y, _mm256_blendv_epi8); OP3("vpblendvb x", I, _mm_blendv_epi8);
    OP3("vblendvps x", F, _mm_blendv_ps);
    OP2("movss", F, _mm_move_ss); OP2("movsd", D, _mm_move_sd);
    OP2("movlhps", F, _mm_movelh_ps); OP2("movhlps", F, _mm_movehl_ps);
    OP1("movshdup y", YF, _mm256_movehdup_ps); OP1("movsldup y", YF, _mm256_moveldup_ps);
    OP1("movddup y", YD, _mm256_movedup_pd);
    OP1("movmskps y", YF, _mm256_movemask_ps); OP1("movmskpd y", YD, _mm256_movemask_pd);
    OP1("movmskps x", F, _mm_movemask_ps);
    OP1("pmovmskb y", Y, _mm256_movemask_epi8); OP1("pmovmskb x", I, _mm_movemask_epi8);
    OP2("testz ps y", YF, _mm256_testz_ps); OP2("testc pd y", YD, _mm256_testc_pd);
    OP2("testnzc ps x", F, _mm_testnzc_ps); OP2("testz pd x", D, _mm_testz_pd);
    OP2("ptestz y", Y, _mm256_testz_si256); OP2("ptestc y", Y, _mm256_testc_si256);
    OP2("ptestnzc y", Y, _mm256_testnzc_si256);
}

#define CMP(p) \
    FOP2("cmpps " #p, YF, YF, CMPPS##p); FOP2("cmppd " #p, D, D, CMPPD##p)
#define CMPDEF(p) \
    static inline YF cmpps_##p(YF a, YF b) { return _mm256_cmp_ps(a, b, p); } \
    static inline D cmppd_##p(D a, D b) { return _mm_cmp_pd(a, b, p); } \
    static inline F cmpss_##p(F a, F b) { return _mm_cmp_ss(a, b, p); }
CMPDEF(0) CMPDEF(1) CMPDEF(2) CMPDEF(3) CMPDEF(4) CMPDEF(5) CMPDEF(6) CMPDEF(7)
CMPDEF(8) CMPDEF(9) CMPDEF(10) CMPDEF(11) CMPDEF(12) CMPDEF(13) CMPDEF(14) CMPDEF(15)
CMPDEF(16) CMPDEF(17) CMPDEF(18) CMPDEF(19) CMPDEF(20) CMPDEF(21) CMPDEF(22) CMPDEF(23)
CMPDEF(24) CMPDEF(25) CMPDEF(26) CMPDEF(27) CMPDEF(28) CMPDEF(29) CMPDEF(30) CMPDEF(31)
#define CMPRUN(p) do { char n_[32]; \
    unsigned mode_; int i; start(); \
    for (mode_ = 0; mode_ < 5; mode_ += 4) for (i = 0; i < N; i++) { \
        YF a = *PA(YF), b = *PB(YF); D c = *PA(D), e = *PB(D); HIDE(a); HIDE(b); HIDE(c); HIDE(e); \
        FLAGGED(YF, cmpps_##p(a, b)); FLAGGED(D, cmppd_##p(c, e)); \
        FLAGGED(F, cmpss_##p(_mm256_castps256_ps128(a), *PB(F))); \
    } snprintf(n_, sizeof n_, "cmp predicate %d", p); report(n_); } while (0)

__attribute__((noinline)) static void compares(void)
{
    CMPRUN(0); CMPRUN(1); CMPRUN(2); CMPRUN(3); CMPRUN(4); CMPRUN(5); CMPRUN(6); CMPRUN(7);
    CMPRUN(8); CMPRUN(9); CMPRUN(10); CMPRUN(11); CMPRUN(12); CMPRUN(13); CMPRUN(14); CMPRUN(15);
    CMPRUN(16); CMPRUN(17); CMPRUN(18); CMPRUN(19); CMPRUN(20); CMPRUN(21); CMPRUN(22); CMPRUN(23);
    CMPRUN(24); CMPRUN(25); CMPRUN(26); CMPRUN(27); CMPRUN(28); CMPRUN(29); CMPRUN(30); CMPRUN(31);
    { unsigned mode_; int i; start();
      for (mode_ = 0; mode_ < 5; mode_ += 4) for (i = 0; i < N; i++) {
          D a = *PA(D), b = *PB(D); HIDE(a); HIDE(b);
          uint64_t f1, f2, f3, f4;
          _mm_setcsr(MODES[mode_]);
          __asm__ volatile("vcomisd %2, %1; pushfq; popq %0" : "=r"(f1) : "x"(a), "x"(b) : "cc");
          __asm__ volatile("vucomisd %2, %1; pushfq; popq %0" : "=r"(f2) : "x"(a), "x"(b) : "cc");
          __asm__ volatile("vcomiss %2, %1; pushfq; popq %0" : "=r"(f3) : "x"(a), "m"(*PB(F)) : "cc");
          __asm__ volatile("vucomiss %2, %1; pushfq; popq %0" : "=r"(f4) : "x"(a), "x"(b) : "cc");
          unsigned csr = _mm_getcsr();
          _mm_setcsr(0x1f80);
          feed64(f1 & 0x8d5); feed64(f2 & 0x8d5); feed64(f3 & 0x8d5); feed64(f4 & 0x8d5); feed64(csr & 63);
      }
      report("comis"); }
}

__attribute__((noinline)) static void conversions(void)
{
    FOP1("cvtdq2ps y", Y, YF, _mm256_cvtepi32_ps);
    FOP1("cvtps2dq y", YF, Y, _mm256_cvtps_epi32);
    FOP1("cvttps2dq y", YF, Y, _mm256_cvttps_epi32);
    FOP1("cvtdq2pd y", I, YD, _mm256_cvtepi32_pd);
    FOP1("cvtpd2dq y", YD, I, _mm256_cvtpd_epi32);
    FOP1("cvttpd2dq y", YD, I, _mm256_cvttpd_epi32);
    FOP1("cvtps2pd y", F, YD, _mm256_cvtps_pd);
    FOP1("cvtpd2ps y", YD, F, _mm256_cvtpd_ps);
    FOP1("cvtdq2ps x", I, F, _mm_cvtepi32_ps);
    FOP1("cvtps2dq x", F, I, _mm_cvtps_epi32);
    FOP1("cvtdq2pd x", I, D, _mm_cvtepi32_pd);
    FOP1("cvtpd2dq x", D, I, _mm_cvtpd_epi32);
    FOP1("cvtps2pd x", F, D, _mm_cvtps_pd);
    FOP1("cvtpd2ps x", D, F, _mm_cvtpd_ps);
    FOP2("cvtss2sd", D, D, CVTSS2SD);
    FOP2("cvtsd2ss", F, F, CVTSD2SS);
    { unsigned mode_; int i; start();
      for (mode_ = 0; mode_ < NMODES; mode_++) for (i = 0; i < N / 2; i++) {
          F a = *PA(F); D b = *PB(D); HIDE(a); HIDE(b);
          uint64_t q = pool[i % NP].q[i % 4];
          volatile F fa; volatile D da;
          _mm_setcsr(MODES[mode_]);
          fa = _mm_cvtsi32_ss(a, (int)q); da = _mm_cvtsi64_sd(b, (long long)q);
          fa = _mm_cvtsi64_ss(fa, (long long)q >> (i % 40)); da = _mm_cvtsi32_sd(da, (int)(q >> 7));
          long long r1 = _mm_cvtss_si64(a), r2 = _mm_cvttss_si64(a), r3 = _mm_cvtsd_si64(b), r4 = _mm_cvttsd_si64(b);
          int s1 = _mm_cvtss_si32(a), s2 = _mm_cvttss_si32(a), s3 = _mm_cvtsd_si32(b), s4 = _mm_cvttsd_si32(b);
          unsigned csr = _mm_getcsr();
          _mm_setcsr(0x1f80);
          F o1 = fa; D o2 = da; feed(&o1, 16); feed(&o2, 16);
          feed64(r1); feed64(r2); feed64(r3); feed64(r4);
          feed64(s1); feed64(s2); feed64(s3); feed64(s4); feed64(csr & 63);
      }
      report("cvt scalar gpr"); }
}

#define SHIFTS(n, f) do { int i; start(); \
    for (i = 0; i < N; i++) { \
        Y a = *PA(Y); I x = _mm256_castsi256_si128(a); HIDE(a); HIDE(x); \
        int c = (int)(rnd() % 70); \
        I count = _mm_cvtsi32_si128(c); if (i % 9 == 0) count = *PB(I); \
        Y r1 = _mm256_##f(a, count); I r2 = _mm_##f(x, count); feed(&r1, 32); feed(&r2, 16); \
        r1 = _mm256_##f(*PB(Y), *PC(I)); feed(&r1, 32); \
    } report(#n); } while (0)

#define IMMSHIFT(op, k) do { \
        Y r1 = _mm256_##op(a, k); I r2 = _mm_##op(x, k); feed(&r1, 32); feed(&r2, 16); \
    } while (0)
#define BYTESHIFT(op, k) do { \
        Y r1 = _mm256_##op##_epi128(a, k); I r2 = _mm_##op##_si128(x, k); feed(&r1, 32); feed(&r2, 16); \
    } while (0)
#define IMMSHIFTS(op) IMMSHIFT(op, 0); IMMSHIFT(op, 1); IMMSHIFT(op, 7); IMMSHIFT(op, 15); \
    IMMSHIFT(op, 16); IMMSHIFT(op, 31); IMMSHIFT(op, 32); IMMSHIFT(op, 63); IMMSHIFT(op, 200)

__attribute__((noinline)) static void shifts(void)
{
    SHIFTS(psllw, sll_epi16); SHIFTS(pslld, sll_epi32); SHIFTS(psllq, sll_epi64);
    SHIFTS(psrlw, srl_epi16); SHIFTS(psrld, srl_epi32); SHIFTS(psrlq, srl_epi64);
    SHIFTS(psraw, sra_epi16); SHIFTS(psrad, sra_epi32);
    { int i; start();
      for (i = 0; i < N; i++) {
          Y a = *PA(Y); I x = _mm256_castsi256_si128(a); HIDE(a); HIDE(x);
          IMMSHIFTS(slli_epi16); IMMSHIFTS(slli_epi32); IMMSHIFTS(slli_epi64);
          IMMSHIFTS(srli_epi16); IMMSHIFTS(srli_epi32); IMMSHIFTS(srli_epi64);
          IMMSHIFTS(srai_epi16); IMMSHIFTS(srai_epi32);
          BYTESHIFT(bslli, 3); BYTESHIFT(bsrli, 13); BYTESHIFT(bslli, 16);
          BYTESHIFT(bsrli, 0);
      }
      report("imm shifts"); }
    OP2("psllvd x", I, _mm_sllv_epi32); OP2("psllvd y", Y, _mm256_sllv_epi32);
    OP2("psllvq y", Y, _mm256_sllv_epi64); OP2("psrlvd y", Y, _mm256_srlv_epi32);
    OP2("psrlvq x", I, _mm_srlv_epi64); OP2("psravd x", I, _mm_srav_epi32);
    OP2("psravd y", Y, _mm256_srav_epi32);
}

__attribute__((noinline)) static void integers(void)
{
    I2(paddb, add_epi8); I2(paddw, add_epi16); I2(paddd, add_epi32); I2(paddq, add_epi64);
    I2(psubb, sub_epi8); I2(psubw, sub_epi16); I2(psubd, sub_epi32); I2(psubq, sub_epi64);
    I2(paddsb, adds_epi8); I2(paddsw, adds_epi16); I2(paddusb, adds_epu8); I2(paddusw, adds_epu16);
    I2(psubsb, subs_epi8); I2(psubsw, subs_epi16); I2(psubusb, subs_epu8); I2(psubusw, subs_epu16);
    I2(pmullw, mullo_epi16); I2(pmulhw, mulhi_epi16); I2(pmulhuw, mulhi_epu16);
    I2(pmuludq, mul_epu32); I2(pmuldq, mul_epi32); I2(pmulld, mullo_epi32);
    I2(pmaddwd, madd_epi16); I2(pmaddubsw, maddubs_epi16); I2(pmulhrsw, mulhrs_epi16);
    I2(psadbw, sad_epu8); I2(pavgb, avg_epu8); I2(pavgw, avg_epu16);
    I2(pcmpeqb, cmpeq_epi8); I2(pcmpeqw, cmpeq_epi16); I2(pcmpeqd, cmpeq_epi32); I2(pcmpeqq, cmpeq_epi64);
    I2(pcmpgtb, cmpgt_epi8); I2(pcmpgtw, cmpgt_epi16); I2(pcmpgtd, cmpgt_epi32); I2(pcmpgtq, cmpgt_epi64);
    I2(pmaxsb, max_epi8); I2(pmaxsw, max_epi16); I2(pmaxsd, max_epi32);
    I2(pmaxub, max_epu8); I2(pmaxuw, max_epu16); I2(pmaxud, max_epu32);
    I2(pminsb, min_epi8); I2(pminsw, min_epi16); I2(pminsd, min_epi32);
    I2(pminub, min_epu8); I2(pminuw, min_epu16); I2(pminud, min_epu32);
    I2(packsswb, packs_epi16); I2(packssdw, packs_epi32); I2(packuswb, packus_epi16); I2(packusdw, packus_epi32);
    I2(punpcklbw, unpacklo_epi8); I2(punpcklwd, unpacklo_epi16); I2(punpckldq, unpacklo_epi32);
    I2(punpcklqdq, unpacklo_epi64);
    I2(punpckhbw, unpackhi_epi8); I2(punpckhwd, unpackhi_epi16); I2(punpckhdq, unpackhi_epi32);
    I2(punpckhqdq, unpackhi_epi64);
    I2(pshufb, shuffle_epi8); I2(psignb, sign_epi8); I2(psignw, sign_epi16); I2(psignd, sign_epi32);
    I2(phaddw, hadd_epi16); I2(phaddd, hadd_epi32); I2(phaddsw, hadds_epi16);
    I2(phsubw, hsub_epi16); I2(phsubd, hsub_epi32); I2(phsubsw, hsubs_epi16);
    I1(pabsb, abs_epi8); I1(pabsw, abs_epi16); I1(pabsd, abs_epi32);
    OP2("pand x", I, _mm_and_si128); OP2("pand y", Y, _mm256_and_si256);
    OP2("por x", I, _mm_or_si128); OP2("por y", Y, _mm256_or_si256);
    OP2("pxor y", Y, _mm256_xor_si256); OP2("pandn y", Y, _mm256_andnot_si256);
}

#define SHUFD(a) _mm256_shuffle_epi32(a, 0x4e)
#define SHUFLW(a) _mm256_shufflelo_epi16(a, 0x1b)
#define SHUFHW(a) _mm256_shufflehi_epi16(a, 0x93)
#define ALIGN(a, b) _mm256_alignr_epi8(a, b, 7)
#define ALIGN20(a, b) _mm256_alignr_epi8(a, b, 20)
#define MPSAD(a, b) _mm256_mpsadbw_epu8(a, b, 0x2d)
#define PERM2F(a, b) _mm256_permute2f128_ps(a, b, 0x31)
#define PERM2D(a, b) _mm256_permute2f128_pd(a, b, 0x8a)
#define PERM2I(a, b) _mm256_permute2x128_si256(a, b, 0x02)
#define PERMQ(a) _mm256_permute4x64_epi64(a, 0x39)
#define PERMPD(a) _mm256_permute4x64_pd(a, 0xd2)
#define PILPS(a) _mm256_permute_ps(a, 0x72)
#define PILPSX(a) _mm_permute_ps(a, 0x1e)
#define PILPD(a) _mm256_permute_pd(a, 0x5)
#define PILPDX(a) _mm_permute_pd(a, 0x1)
#define INS128(a, b) _mm256_insertf128_ps(a, _mm256_castps256_ps128(b), 1)
#define INS128I(a, b) _mm256_inserti128_si256(a, _mm256_extracti128_si256(b, 1), 0)
#define EXT128(a) _mm256_extractf128_pd(a, 1)
#define EXT128I(a) _mm256_extracti128_si256(a, 1)

__attribute__((noinline)) static void permutes(void)
{
    OP1("pshufd y", Y, SHUFD); OP1("pshuflw y", Y, SHUFLW); OP1("pshufhw y", Y, SHUFHW);
    OP2("palignr y", Y, ALIGN); OP2("palignr20 y", Y, ALIGN20); OP2("mpsadbw y", Y, MPSAD);
    OP2("perm2f128ps", YF, PERM2F); OP2("perm2f128pd", YD, PERM2D); OP2("perm2i128", Y, PERM2I);
    OP1("permq", Y, PERMQ); OP1("permpd", YD, PERMPD);
    OP1("permilps y", YF, PILPS); OP1("permilps x", F, PILPSX);
    OP1("permilpd y", YD, PILPD); OP1("permilpd x", D, PILPDX);
    { int i; start();
      for (i = 0; i < N; i++) {
          YF a = *PA(YF); YD b = *PA(YD); Y c = *PB(Y), e = *PC(Y); HIDE(a); HIDE(b); HIDE(c); HIDE(e);
          YF r1 = _mm256_permutevar_ps(a, c); YD r2 = _mm256_permutevar_pd(b, c);
          F r3 = _mm_permutevar_ps(_mm256_castps256_ps128(a), _mm256_castsi256_si128(e));
          D r4 = _mm_permutevar_pd(_mm256_castpd256_pd128(b), _mm256_castsi256_si128(e));
          Y r5 = _mm256_permutevar8x32_epi32(e, c); YF r6 = _mm256_permutevar8x32_ps(a, c);
          YF r7 = _mm256_permutevar_ps(*PA(YF), *PC(Y));
          feed(&r1, 32); feed(&r2, 32); feed(&r3, 16); feed(&r4, 16); feed(&r5, 32); feed(&r6, 32); feed(&r7, 32);
      }
      report("variable permutes"); }
    OP2("insertf128", YF, INS128); OP2("inserti128", Y, INS128I);
    OP1("extractf128", YD, EXT128); OP1("extracti128", Y, EXT128I);
    OP1("pmovsxbw y", I, _mm256_cvtepi8_epi16); OP1("pmovsxbd y", I, _mm256_cvtepi8_epi32);
    OP1("pmovsxbq y", I, _mm256_cvtepi8_epi64); OP1("pmovsxwd y", I, _mm256_cvtepi16_epi32);
    OP1("pmovsxwq y", I, _mm256_cvtepi16_epi64); OP1("pmovsxdq y", I, _mm256_cvtepi32_epi64);
    OP1("pmovzxbw y", I, _mm256_cvtepu8_epi16); OP1("pmovzxbd y", I, _mm256_cvtepu8_epi32);
    OP1("pmovzxbq y", I, _mm256_cvtepu8_epi64); OP1("pmovzxwd y", I, _mm256_cvtepu16_epi32);
    OP1("pmovzxwq y", I, _mm256_cvtepu16_epi64); OP1("pmovzxdq y", I, _mm256_cvtepu32_epi64);
    OP1("pbroadcastb x", I, _mm_broadcastb_epi8); OP1("pbroadcastb y", I, _mm256_broadcastb_epi8);
    OP1("pbroadcastw x", I, _mm_broadcastw_epi16); OP1("pbroadcastw y", I, _mm256_broadcastw_epi16);
    OP1("pbroadcastd x", I, _mm_broadcastd_epi32); OP1("pbroadcastd y", I, _mm256_broadcastd_epi32);
    OP1("pbroadcastq x", I, _mm_broadcastq_epi64); OP1("pbroadcastq y", I, _mm256_broadcastq_epi64);
    OP1("broadcastss y", F, _mm256_broadcastss_ps); OP1("broadcastsd y", D, _mm256_broadcastsd_pd);
    OP1("broadcastss x", F, _mm_broadcastss_ps); OP1("broadcasti128", I, _mm256_broadcastsi128_si256);
    { int i; start();
      for (i = 0; i < N; i++) {
          const uint8_t *p = &pool[i % NP].b[i % 13];
          YF a = _mm256_broadcast_ss((const float *)p); F b = _mm_broadcast_ss((const float *)p);
          YD c = _mm256_broadcast_sd((const double *)p); YF d = _mm256_broadcast_ps((const F *)p);
          YD e = _mm256_broadcast_pd((const D *)p);
          Y f = _mm256_set1_epi8(p[0]), g = _mm256_set1_epi16(*(const short *)(p + 1));
          Y h = _mm256_set1_epi32(*(const int *)(p + 2)), j = _mm256_set1_epi64x(*(const long long *)(p + 3));
          feed(&a, 32); feed(&b, 16); feed(&c, 32); feed(&d, 32); feed(&e, 32);
          feed(&f, 32); feed(&g, 32); feed(&h, 32); feed(&j, 32);
      }
      report("broadcast memory"); }
    /* legacy SSE keeps the upper half, VEX.128 clears it, VZEROUPPER and VZEROALL */
    { int i; start();
      for (i = 0; i < N; i++) {
          Y a = *PA(Y), b = *PB(Y), r1, r2, r3, r4;
          I x = *PC(I);
          __asm__ volatile("vmovdqa %1, %%ymm1; paddb %2, %%xmm1; vmovdqa %%ymm1, %0"
                           : "=m"(r1) : "m"(a), "x"(x) : "xmm1");
          __asm__ volatile("vmovdqa %1, %%ymm1; vpaddb %2, %%xmm1, %%xmm1; vmovdqa %%ymm1, %0"
                           : "=m"(r2) : "m"(a), "x"(x) : "xmm1");
          __asm__ volatile("vmovdqa %1, %%ymm1; vmovdqa %2, %%ymm9; vzeroupper; vpor %%ymm9, %%ymm1, %%ymm1; "
                           "vmovdqa %%ymm1, %0" : "=m"(r3) : "m"(a), "m"(b) : "xmm1", "xmm9");
          __asm__ volatile("vmovdqa %1, %%ymm9; vzeroall; vmovdqa %%ymm9, %0"
                           : "=m"(r4) : "m"(a) : "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7",
                             "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15");
          feed(&r1, 32); feed(&r2, 32); feed(&r3, 32); feed(&r4, 32);
      }
      report("upper halves"); }
}

#define GATHER(n, T, E, f, idx_t, scale) do { \
        T src = *PA(T), mask = *PB(T); idx_t index; \
        uint32_t ip[8]; \
        unsigned k; for (k = 0; k < 8; k++) ip[k] = (uint32_t)((int)(rnd() % 64) - 32); \
        if (i % 3 == 0) for (k = 1; k < 8; k += 2) ip[k] = ip[0]; \
        memcpy(&index, ip, sizeof index); HIDE(index); \
        T r = f(src, (const void *)base, index, mask, scale); feed(&r, sizeof r); \
    } while (0)
#define G64(n, T, f, idx_t, scale) do { \
        T src = *PA(T), mask = *PB(T); idx_t index; \
        int64_t ip[4]; \
        unsigned k; for (k = 0; k < 4; k++) ip[k] = (int64_t)(rnd() % 64) - 32; \
        memcpy(&index, ip, sizeof index); HIDE(index); \
        T r = f(src, (const void *)base, index, mask, scale); feed(&r, sizeof r); \
    } while (0)
__attribute__((noinline)) static void gathers(void)
{
    static uint8_t area[2048];
    const uint8_t *base = area + 1024;
    int i, k;
    for (k = 0; k < 2048; k++) area[k] = (uint8_t)rnd();
    start();
    for (i = 0; i < N; i++) {
        GATHER(a, I, int, _mm_mask_i32gather_epi32, I, 4);
        GATHER(b, Y, int, _mm256_mask_i32gather_epi32, Y, 2);
        GATHER(c, F, float, _mm_mask_i32gather_ps, I, 8);
        GATHER(d, YF, float, _mm256_mask_i32gather_ps, Y, 1);
        GATHER(e, D, double, _mm_mask_i32gather_pd, I, 8);
        GATHER(f, YD, double, _mm256_mask_i32gather_pd, I, 4);
        GATHER(g, I, long long, _mm_mask_i32gather_epi64, I, 8);
        GATHER(h, Y, long long, _mm256_mask_i32gather_epi64, I, 2);
        G64(j, I, _mm_mask_i64gather_epi32, I, 4);
        G64(k, I, _mm256_mask_i64gather_epi32, Y, 4);
        G64(l, F, _mm_mask_i64gather_ps, I, 8);
        G64(m, F, _mm256_mask_i64gather_ps, Y, 2);
        G64(n, D, _mm_mask_i64gather_pd, I, 8);
        G64(o, YD, _mm256_mask_i64gather_pd, Y, 4);
        G64(p, I, _mm_mask_i64gather_epi64, I, 1);
        G64(q, Y, _mm256_mask_i64gather_epi64, Y, 8);
    }
    report("gathers");
}

static sigjmp_buf env;
static volatile uintptr_t fault_at;
static volatile uint32_t fault_mask[8], fault_dest[8];

static void on_fault(int sig, siginfo_t *si, void *uc_)
{
    fault_at = (uintptr_t)si->si_addr;
    siglongjmp(env, 1);
}

/* Faults: masked-off elements never fault, a partial gather keeps what it has done, a masked store
   that faults writes nothing. */
__attribute__((noinline)) static void faults(void)
{
    uint8_t *m = mmap(0, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    int i, k;
    for (k = 0; k < 4096; k++) m[k] = (uint8_t)(k * 7);
    mprotect(m + 4096, (1 << 20) - 4096, PROT_NONE);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_fault;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, 0);
    start();
    for (i = 0; i < 64; i++) {
        uint8_t *p = m + 4096 - 4 * (i % 9);
        uint32_t mw[8];
        for (k = 0; k < 8; k++) mw[k] = (i % 2 ? k < i % 9 : (rnd() & 1)) ? 0x80000000u : 0x7fffffffu;
        Y mask = _mm256_loadu_si256((const Y *)mw);
        Y val = *PA(Y);
        fault_at = 0;
        if (sigsetjmp(env, 1) == 0) {
            Y r = _mm256_maskload_epi32((const int *)p, mask);
            YD r2 = _mm256_maskload_pd((const double *)p, mask);
            F r3 = _mm_maskload_ps((const float *)p, _mm256_castsi256_si128(mask));
            feed(&r, 32); feed(&r2, 32); feed(&r3, 16);
        }
        feed64(fault_at ? fault_at - (uintptr_t)m : 0);
        fault_at = 0;
        if (sigsetjmp(env, 1) == 0) {
            _mm256_maskstore_epi32((int *)p, mask, val);
        }
        feed64(fault_at != 0);   /* which byte of a store is reported varies by CPU */
        feed(m + 4096 - 64, 64);
        fault_at = 0;
        if (sigsetjmp(env, 1) == 0) {
            _mm_maskstore_epi64((long long *)p, _mm256_castsi256_si128(mask), _mm256_castsi256_si128(val));
        }
        feed64(fault_at != 0);   /* which byte of a store is reported varies by CPU */
        feed(m + 4096 - 64, 64);
        fault_at = 0;
        if (sigsetjmp(env, 1) == 0) {
            _mm_maskmoveu_si128(_mm256_castsi256_si128(val), _mm256_castsi256_si128(mask), (char *)p - 8);
        }
        feed64(fault_at != 0);   /* which byte of a store is reported varies by CPU */
        feed(m + 4096 - 64, 64);
    }
    report("maskload maskstore");
    start();
    for (i = 0; i < 32; i++) {
        int32_t idx[8];
        uint32_t mw[8], dw[8], mo[8], dd[8];
        for (k = 0; k < 8; k++) {
            idx[k] = k * 4 + ((k >= i % 8 && (i & 8)) ? 8192 : 0) - ((i & 16) && k == 5 ? -8192 : 0);
            mw[k] = (i % 3 == 0 || (rnd() & 1)) ? 0xffffffffu : 0;
            dw[k] = (uint32_t)rnd();
        }
        memset(mo, 0xee, sizeof mo);
        memset(dd, 0xee, sizeof dd);
        fault_at = 0;
        if (sigsetjmp(env, 1) == 0) {
            register Y d __asm__("ymm1") = _mm256_loadu_si256((const Y *)dw);
            register Y vm __asm__("ymm2") = _mm256_loadu_si256((const Y *)mw);
            register Y ix __asm__("ymm3") = _mm256_loadu_si256((const Y *)idx);
            __asm__ volatile("vpgatherdd %1, (%3,%2,4), %0" : "+x"(d), "+x"(vm) : "x"(ix), "r"(m + 4096 - 128) : "memory");
            _mm256_storeu_si256((Y *)dd, d);
            _mm256_storeu_si256((Y *)mo, vm);
        }
        feed64(fault_at ? fault_at - (uintptr_t)m : 0);
        feed(dd, 32);
        feed(mo, 32);
    }
    report("gather faults");
    signal(SIGSEGV, SIG_DFL);
}

__attribute__((noinline)) static void memory(void)
{
    static uint8_t a[256] __attribute__((aligned(64))), b[256] __attribute__((aligned(64)));
    int i, k;
    start();
    for (i = 0; i < N; i++) {
        for (k = 0; k < 256; k++) { a[k] = (uint8_t)rnd(); b[k] = 0; }
        int o = i % 31;
        _mm256_store_si256((Y *)b, _mm256_load_si256((const Y *)(a + 32)));
        _mm256_storeu_si256((Y *)(b + 33 + o), _mm256_loadu_si256((const Y *)(a + o)));
        _mm256_stream_si256((Y *)(b + 96), _mm256_stream_load_si256((const Y *)(a + 64)));
        _mm256_store_ps((float *)(b + 128), _mm256_load_ps((const float *)(a + 96)));
        _mm_storeu_si128((I *)(b + 160 + o % 5), _mm_loadu_si128((const I *)(a + 5 + o)));
        _mm_stream_pd((double *)(b + 192), _mm_load_pd((const double *)(a + 128)));
        _mm_storeh_pd((double *)(b + 208), _mm_loadh_pd(_mm_setzero_pd(), (const double *)(a + o)));
        _mm_storel_pi((__m64 *)(b + 216), _mm_loadl_pi(_mm_setzero_ps(), (const __m64 *)(a + 3 + o)));
        _mm_store_ss((float *)(b + 224), _mm_load_ss((const float *)(a + 7 + o)));
        _mm_store_sd((double *)(b + 232), _mm_load_sd((const double *)(a + 9 + o)));
        _mm_storeu_si64(b + 240, _mm_loadu_si64(a + 11 + o));
        *(int *)(b + 248) = _mm_cvtsi128_si32(_mm_cvtsi32_si128(*(const int *)(a + 13 + o)));
        feed(b, 256);
        long long q = _mm_cvtsi128_si64(_mm_cvtsi64_si128(*(const long long *)(a + 17 + o)));
        feed64(q);
        _mm256_lddqu_si256((const Y *)(a + 1));
        Y l = _mm256_lddqu_si256((const Y *)(a + 3 + o));
        feed(&l, 32);
        unsigned csr;
        __asm__ volatile("vldmxcsr %1; vstmxcsr %0" : "=m"(csr) : "m"(MODES[i % NMODES]));
        feed64(csr);
        _mm_setcsr(0x1f80);
    }
    report("vmov memory");
}

int main(void)
{
    init_pool();
    float_arithmetic();
    float_logic();
    compares();
    conversions();
    shifts();
    integers();
    permutes();
    gathers();
    faults();
    memory();
    return 0;
}
