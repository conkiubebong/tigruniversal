/* Every SSE, SSE2 and MMX instruction, register and memory forms, under all MXCSR modes. */
#include "fpcommon.h"

#define MODES 12
static const uint32_t modes[MODES] = {
    0x1f80, 0x3f80, 0x5f80, 0x7f80,          /* rounding */
    0x9f80, 0x1fc0, 0x9fc0, 0xffc0,          /* FTZ, DAZ */
    0xbf80, 0x3fc0, 0x5fc0, 0x7fc0,
};
#define N 40

static V A[N], B[N];

static void set_mxcsr(uint32_t v) { __asm__ volatile("ldmxcsr %0" : : "m"(v)); }
static uint32_t get_mxcsr(void) { uint32_t v; __asm__ volatile("stmxcsr %0" : "=m"(v)); return v; }

typedef void (*op2)(V *, const V *);

#define OP(name, insn) \
    static void r_##name(V *d, const V *s) { \
        __asm__ volatile("movdqu %0,%%xmm0\n\tmovdqu %1,%%xmm9\n\t" insn " %%xmm9,%%xmm0\n\tmovdqu %%xmm0,%0" \
                         : "+m"(*d) : "m"(*s) : "xmm0", "xmm9"); } \
    static void m_##name(V *d, const V *s) { \
        __asm__ volatile("movdqu %0,%%xmm10\n\t" insn " %1,%%xmm10\n\tmovdqu %%xmm10,%0" \
                         : "+m"(*d) : "m"(*s) : "xmm10"); }

/* Scalar and narrowing forms read less than 16 bytes from memory; the source stays aligned. */
#define ALL_OPS \
    X(addps) X(addpd) X(addss) X(addsd) X(subps) X(subpd) X(subss) X(subsd) \
    X(mulps) X(mulpd) X(mulss) X(mulsd) X(divps) X(divpd) X(divss) X(divsd) \
    X(minps) X(minpd) X(minss) X(minsd) X(maxps) X(maxpd) X(maxss) X(maxsd) \
    X(sqrtps) X(sqrtpd) X(sqrtss) X(sqrtsd) X(rsqrtps) X(rsqrtss) X(rcpps) X(rcpss) \
    X(andps) X(andpd) X(andnps) X(andnpd) X(orps) X(orpd) X(xorps) X(xorpd) \
    X(unpcklps) X(unpcklpd) X(unpckhps) X(unpckhpd) \
    X(cvtps2pd) X(cvtpd2ps) X(cvtss2sd) X(cvtsd2ss) X(cvtdq2ps) X(cvtps2dq) X(cvttps2dq) \
    X(cvttpd2dq) X(cvtdq2pd) X(cvtpd2dq) \
    X(punpcklbw) X(punpcklwd) X(punpckldq) X(punpcklqdq) X(punpckhbw) X(punpckhwd) X(punpckhdq) X(punpckhqdq) \
    X(packsswb) X(packssdw) X(packuswb) X(pcmpgtb) X(pcmpgtw) X(pcmpgtd) X(pcmpeqb) X(pcmpeqw) X(pcmpeqd) \
    X(psrlw) X(psrld) X(psrlq) X(paddq) X(pmullw) X(psubusb) X(psubusw) X(pminub) X(pand) X(paddusb) \
    X(paddusw) X(pmaxub) X(pandn) X(pavgb) X(psraw) X(psrad) X(pavgw) X(pmulhuw) X(pmulhw) X(psubsb) \
    X(psubsw) X(pminsw) X(por) X(paddsb) X(paddsw) X(pmaxsw) X(pxor) X(psllw) X(pslld) X(psllq) \
    X(pmuludq) X(pmaddwd) X(psadbw) X(psubb) X(psubw) X(psubd) X(psubq) X(paddb) X(paddw) X(paddd)

#define X(n) OP(n, #n)
ALL_OPS
#undef X
#define CMP(p) OP(cmpps##p, "cmpps $" #p ",") OP(cmppd##p, "cmppd $" #p ",") \
    OP(cmpss##p, "cmpss $" #p ",") OP(cmpsd##p, "cmpsd $" #p ",")
CMP(0) CMP(1) CMP(2) CMP(3) CMP(4) CMP(5) CMP(6) CMP(7)
#define SHUF(i) OP(shufps##i, "shufps $" #i ",") OP(shufpd##i, "shufpd $" #i ",") \
    OP(pshufd##i, "pshufd $" #i ",") OP(pshuflw##i, "pshuflw $" #i ",") OP(pshufhw##i, "pshufhw $" #i ",")
SHUF(0) SHUF(1) SHUF(0x1b) SHUF(0x4e) SHUF(0xb1) SHUF(0xff)

static void run(const char *name, op2 reg, op2 mem)
{
    int m, i;
    start();
    for (m = 0; m < MODES; m++) {
        for (i = 0; i < N; i++) {
            V r = A[i], s = A[i];
            uint32_t a, b;
            set_mxcsr(modes[m]);
            reg(&r, &B[i]);
            a = get_mxcsr();
            set_mxcsr(modes[m]);
            mem(&s, &B[i]);
            b = get_mxcsr();
            feed(&r, 16); feed(&s, 16); feed(&a, 4); feed(&b, 4);
            if (verbose)
                printf("  %s mode %04x a %016llx %016llx b %016llx %016llx -> %016llx %016llx / %016llx %016llx %04x %04x\n",
                       name, modes[m], (unsigned long long)A[i].q[1], (unsigned long long)A[i].q[0],
                       (unsigned long long)B[i].q[1], (unsigned long long)B[i].q[0],
                       (unsigned long long)r.q[1], (unsigned long long)r.q[0],
                       (unsigned long long)s.q[1], (unsigned long long)s.q[0], a, b);
        }
    }
    set_mxcsr(0x1f80);
    report(name);
}

#define SHIFT(n, c) do { int i; start(); for (i = 0; i < N; i++) { V r = A[i]; \
    __asm__ volatile("movdqu %0,%%xmm11\n\t" #n " $" #c ",%%xmm11\n\tmovdqu %%xmm11,%0" : "+m"(r) : : "xmm11"); \
    feed(&r, 16); } report(#n " $" #c); } while (0)
#define SHIFTS(c) SHIFT(psrlw, c); SHIFT(psraw, c); SHIFT(psllw, c); SHIFT(psrld, c); SHIFT(psrad, c); \
    SHIFT(pslld, c); SHIFT(psrlq, c); SHIFT(psllq, c); SHIFT(psrldq, c); SHIFT(pslldq, c)

/* Shift counts from a register: in range, at the limit and far out of range. */
static void shift_reg(void)
{
    static const uint64_t counts[] = {0, 1, 7, 15, 16, 31, 32, 63, 64, 65, 255, 0x100000000ull, ~0ull};
    unsigned k;
    int i;
#define SR(n) do { start(); for (k = 0; k < COUNT(counts); k++) for (i = 0; i < 8; i++) { \
        V c, r = A[i]; c.q[0] = counts[k]; c.q[1] = rnd(); r_##n(&r, &c); feed(&r, 16); } report(#n " counts"); } while (0)
    SR(psllw); SR(pslld); SR(psllq); SR(psrlw); SR(psrld); SR(psrlq); SR(psraw); SR(psrad);
}

#define TO_GPR(name, insn, reg, ...) do { int m, i; start(); for (m = 0; m < 4; m++) for (i = 0; i < N; i++) { \
    uint64_t r = 0x1122334455667788ull; uint32_t a; set_mxcsr(modes[m]); \
    __asm__ volatile("movdqu %1,%%xmm12\n\t" insn " %%xmm12,%" reg "0" : "+r"(r) : "m"(A[i]) : "xmm12"); \
    a = get_mxcsr(); feed64(r); feed(&a, 4); } set_mxcsr(0x1f80); report(name); } while (0)

#define TO_GPR_MEM(name, insn, reg) do { int m, i; start(); for (m = 0; m < 4; m++) for (i = 0; i < N; i++) { \
    uint64_t r = 0x1122334455667788ull; uint32_t a; set_mxcsr(modes[m]); \
    __asm__ volatile(insn " %1,%" reg "0" : "+r"(r) : "m"(A[i])); \
    a = get_mxcsr(); feed64(r); feed(&a, 4); } set_mxcsr(0x1f80); report(name); } while (0)

#define FROM_GPR(name, insn, reg) do { int m, i; start(); for (m = 0; m < 4; m++) for (i = 0; i < N; i++) { \
    V r = A[i], s = A[i]; uint64_t g = B[i].q[0]; uint32_t a; if (i < 4) g = i == 0 ? 0x8000000000000000ull : i == 1 ? 0x7fffffffffffffffull : i == 2 ? 0xffffffff80000001ull : 16777217; \
    set_mxcsr(modes[m]); \
    __asm__ volatile("movdqu %0,%%xmm13\n\t" insn " %" reg "1,%%xmm13\n\tmovdqu %%xmm13,%0" : "+m"(r) : "r"(g) : "xmm13"); \
    __asm__ volatile("movdqu %0,%%xmm14\n\t" insn " %1,%%xmm14\n\tmovdqu %%xmm14,%0" : "+m"(s) : "m"(g) : "xmm14"); \
    a = get_mxcsr(); feed(&r, 16); feed(&s, 16); feed(&a, 4); } set_mxcsr(0x1f80); report(name); } while (0)

#define COMI(n) do { int i, j; start(); for (i = 0; i < 24; i++) for (j = 0; j < 24; j++) { \
    V a, b; uint64_t f, g; uint32_t x; \
    a.q[0] = rnd(); b.q[0] = rnd(); \
    if (strstr(#n, "ss")) { a.d[0] = F32[i]; b.d[0] = F32[j]; } else { a.q[0] = F64[i]; b.q[0] = F64[j]; } \
    set_mxcsr(0x1f80); \
    __asm__ volatile("movdqu %2,%%xmm0\n\tmovdqu %3,%%xmm1\n\tstc\n\tmov $0x7fffffff,%%eax\n\tadd $1,%%eax\n\t" #n " %%xmm1,%%xmm0\n\tpushfq\n\tpopq %0\n\t" \
                     #n " %3,%%xmm0\n\tpushfq\n\tpopq %1" : "=r"(f), "=r"(g) : "m"(a), "m"(b) : "xmm0", "xmm1", "eax", "cc"); \
    x = get_mxcsr(); feed64(f & 0x8d5); feed64(g & 0x8d5); feed(&x, 4); } report(#n); } while (0)

static void moves(void)
{
    int i;
    V out[4], d, s;
    uint8_t buf[64];
    uint64_t g;
    start();
    for (i = 0; i < N; i++) {
        d = A[i];
        s = B[i];
#define MV(insn) do { V r = d; __asm__ volatile("movdqu %0,%%xmm2\n\tmovdqu %1,%%xmm3\n\t" insn "\n\tmovdqu %%xmm2,%0" \
            : "+m"(r) : "m"(s) : "xmm2", "xmm3", "rax", "memory"); feed(&r, 16); } while (0)
        MV("movss %%xmm3,%%xmm2");
        MV("movsd %%xmm3,%%xmm2");
        MV("movss %1,%%xmm2");
        MV("movsd %1,%%xmm2");
        MV("movups %1,%%xmm2");
        { static uint8_t un[48] __attribute__((aligned(16))); memcpy(un + 3, &s, 16); memcpy(un + 19, &d, 16);
          MV("movups %1,%%xmm2"); V r1, r2, r3;
          __asm__ volatile("movups (%0),%%xmm2\n\tmovupd 7(%0),%%xmm3\n\tmovdqu 9(%0),%%xmm4\n\tmovdqu %%xmm2,%1\n\tmovdqu %%xmm3,%2\n\tmovdqu %%xmm4,%3"
                           : : "r"(un + 3), "m"(r1), "m"(r2), "m"(r3) : "xmm2", "xmm3", "xmm4", "memory");
          feed(&r1, 16); feed(&r2, 16); feed(&r3, 16); }
        MV("movupd %1,%%xmm2");
        MV("movaps %1,%%xmm2");
        MV("movapd %%xmm3,%%xmm2");
        MV("movdqa %1,%%xmm2");
        MV("movdqu %%xmm3,%%xmm2");
        MV("movhlps %%xmm3,%%xmm2");
        MV("movlhps %%xmm3,%%xmm2");
        MV("movlps %1,%%xmm2");
        MV("movhps %1,%%xmm2");
        MV("movlpd %1,%%xmm2");
        MV("movhpd %1,%%xmm2");
        MV("movq %%xmm3,%%xmm2");
        MV("movq %1,%%xmm2");
        MV("movd %1,%%xmm2");
        MV("mov %1,%%rax\n\tmovd %%eax,%%xmm2");
        MV("mov %1,%%rax\n\tmovq %%rax,%%xmm2");
        /* Stores into a canary buffer. */
#define ST(insn) do { memset(buf, 0xa5, sizeof buf); __asm__ volatile("movdqu %1,%%xmm4\n\tlea %0,%%rax\n\t" insn \
            : "+m"(buf) : "m"(s) : "xmm4", "rax", "memory"); feed(buf, sizeof buf); } while (0)
        ST("movss %%xmm4,3(%%rax)");
        ST("movsd %%xmm4,5(%%rax)");
        ST("movups %%xmm4,7(%%rax)");
        ST("movupd %%xmm4,1(%%rax)");
        ST("movdqu %%xmm4,9(%%rax)");
        ST("movlps %%xmm4,3(%%rax)");
        ST("movhps %%xmm4,3(%%rax)");
        ST("movlpd %%xmm4,3(%%rax)");
        ST("movhpd %%xmm4,3(%%rax)");
        ST("movd %%xmm4,3(%%rax)");
        ST("movq %%xmm4,3(%%rax)");
        ST("add $15,%%rax\n\tand $-16,%%rax\n\tmovaps %%xmm4,(%%rax)\n\tmovapd %%xmm4,16(%%rax)");
        ST("add $15,%%rax\n\tand $-16,%%rax\n\tmovdqa %%xmm4,(%%rax)\n\tmovntdq %%xmm4,16(%%rax)");
        ST("add $15,%%rax\n\tand $-16,%%rax\n\tmovntps %%xmm4,(%%rax)\n\tmovntpd %%xmm4,16(%%rax)");
        ST("movq %%xmm4,%%rdx\n\tmovnti %%rdx,3(%%rax)\n\tmovnti %%edx,21(%%rax)\n\tsfence\n\tmfence\n\tlfence\n\tclflush (%%rax)\n\tpause\n\tprefetcht0 (%%rax)");
        /* maskmovdqu writes only the selected bytes. */
        memset(buf, 0x5a, sizeof buf);
        __asm__ volatile("movdqu %0,%%xmm5\n\tmovdqu %1,%%xmm6\n\tmaskmovdqu %%xmm6,%%xmm5"
                         : : "m"(d), "m"(s), "D"(buf + 3) : "xmm5", "xmm6", "memory");
        feed(buf, sizeof buf);
        g = 0;
        __asm__ volatile("movdqu %1,%%xmm7\n\tmovd %%xmm7,%k0" : "+r"(g) : "m"(s) : "xmm7");
        feed64(g);
        __asm__ volatile("movdqu %1,%%xmm7\n\tmovq %%xmm7,%0" : "+r"(g) : "m"(s) : "xmm7");
        feed64(g);
    }
    (void)out;
    report("moves");
}

static void extract_insert(void)
{
    int i;
    start();
    for (i = 0; i < N; i++) {
        V r = A[i];
        uint64_t g = B[i].q[0], a = ~0ull, b = ~0ull, c = ~0ull, d = ~0ull;
        __asm__ volatile("movdqu %0,%%xmm8\n\tpinsrw $0,%k1,%%xmm8\n\tpinsrw $5,%2,%%xmm8\n\tpinsrw $15,%k1,%%xmm8\n\tmovdqu %%xmm8,%0"
                         : "+m"(r) : "r"(g), "m"(B[i]) : "xmm8");
        __asm__ volatile("movdqu %4,%%xmm8\n\tpextrw $0,%%xmm8,%k0\n\tpextrw $7,%%xmm8,%k1\n\tpextrw $11,%%xmm8,%k2\n\tpmovmskb %%xmm8,%k3"
                         : "+r"(a), "+r"(b), "+r"(c), "+r"(d) : "m"(B[i]) : "xmm8");
        feed(&r, 16); feed64(a); feed64(b); feed64(c); feed64(d);
        __asm__ volatile("movdqu %2,%%xmm8\n\tmovmskps %%xmm8,%k0\n\tmovmskpd %%xmm8,%k1"
                         : "+r"(a), "+r"(b) : "m"(A[i]) : "xmm8");
        feed64(a); feed64(b);
    }
    report("pinsrw/pextrw/movmsk");
}

/* MMX: a = mm0, b = mm1 or 8 bytes of memory. */
#define MMX(n) do { int i; start(); for (i = 0; i < N; i++) { uint64_t r, s; \
    __asm__ volatile("movq %2,%%mm0\n\tmovq %3,%%mm1\n\t" #n " %%mm1,%%mm0\n\tmovq %%mm0,%0\n\tmovq %2,%%mm7\n\t" #n " %3,%%mm7\n\tmovq %%mm7,%1\n\temms" \
                     : "=m"(r), "=m"(s) : "m"(A[i].q[0]), "m"(B[i].q[0]) : "memory"); \
    feed64(r); feed64(s); } report("mmx " #n); } while (0)
#define MMXI(n, c, SRC) do { int i; start(); for (i = 0; i < N; i++) { uint64_t r; \
    __asm__ volatile("movq %1,%%mm2\n\t" #n " $" #c "," SRC "%%mm2\n\tmovq %%mm2,%0\n\temms" : "=m"(r) : "m"(A[i].q[0])); \
    feed64(r); } report("mmx " #n " $" #c); } while (0)

static void mmx(void)
{
    int i;
    MMX(punpcklbw); MMX(punpcklwd); MMX(punpckldq); MMX(punpckhbw); MMX(punpckhwd); MMX(punpckhdq);
    MMX(packsswb); MMX(packssdw); MMX(packuswb); MMX(pcmpgtb); MMX(pcmpgtw); MMX(pcmpgtd); MMX(pcmpeqb);
    MMX(pcmpeqw); MMX(pcmpeqd); MMX(psrlw); MMX(psrld); MMX(psrlq); MMX(paddq); MMX(pmullw); MMX(psubusb);
    MMX(psubusw); MMX(pminub); MMX(pand); MMX(paddusb); MMX(paddusw); MMX(pmaxub); MMX(pandn); MMX(pavgb);
    MMX(psraw); MMX(psrad); MMX(pavgw); MMX(pmulhuw); MMX(pmulhw); MMX(psubsb); MMX(psubsw); MMX(pminsw);
    MMX(por); MMX(paddsb); MMX(paddsw); MMX(pmaxsw); MMX(pxor); MMX(psllw); MMX(pslld); MMX(psllq);
    MMX(pmuludq); MMX(pmaddwd); MMX(psadbw); MMX(psubb); MMX(psubw); MMX(psubd); MMX(psubq); MMX(paddb);
    MMX(paddw); MMX(paddd);
    MMXI(pshufw, 0x1b, "%%mm2,"); MMXI(pshufw, 0xb4, "%1,"); MMXI(psrlw, 3, ""); MMXI(psraw, 9, ""); MMXI(psllw, 15, ""); MMXI(psrld, 1, ""); MMXI(psrad, 40, "");
    MMXI(pslld, 31, ""); MMXI(psrlq, 63, ""); MMXI(psllq, 5, "");
    start();
    for (i = 0; i < N; i++) {
        V x = A[i], y = A[i], z = A[i];
        uint64_t a = B[i].q[0], g = ~0ull, h = ~0ull, p, q, r, c, d, e;
        uint8_t buf[24];
        uint32_t fl;
        set_mxcsr(modes[i % 4]);
        __asm__ volatile(
            "movdqu %0,%%xmm0\n\tmovdqu %1,%%xmm1\n\tmovdqu %2,%%xmm2\n\t"
            "movq %3,%%mm0\n\tcvtpi2ps %%mm0,%%xmm0\n\tcvtpi2ps %3,%%xmm1\n\tcvtpi2pd %%mm0,%%xmm2\n\t"
            "movdqu %%xmm0,%0\n\tmovdqu %%xmm1,%1\n\tmovdqu %%xmm2,%2\n\temms"
            : "+m"(x), "+m"(y), "+m"(z) : "m"(a) : "xmm0", "xmm1", "xmm2");
        feed(&x, 16); feed(&y, 16); feed(&z, 16);
        __asm__ volatile("cvtpi2pd %1,%%xmm0\n\tmovdqu %%xmm0,%0" : "=m"(x) : "m"(a) : "xmm0");
        feed(&x, 16);
        __asm__ volatile(
            "movdqu %6,%%xmm3\n\tcvtps2pi %%xmm3,%%mm3\n\tcvttps2pi %6,%%mm4\n\tcvtpd2pi %6,%%mm5\n\t"
            "movq %%mm3,%0\n\tmovq %%mm4,%1\n\tmovq %%mm5,%2\n\tcvttpd2pi %%xmm3,%%mm6\n\tmovq %%mm6,%3\n\t"
            "movdq2q %%xmm3,%%mm1\n\tmovq2dq %%mm1,%%xmm4\n\tmovq %%xmm4,%4\n\t"
            "movd %%mm1,%k5\n\temms"
            : "=m"(p), "=m"(q), "=m"(r), "=m"(c), "=m"(d), "+r"(g)
            : "m"(A[i]) : "xmm3", "xmm4");
        fl = get_mxcsr();
        feed64(p); feed64(q); feed64(r); feed64(c); feed64(d); feed64(g); feed(&fl, 4);
        __asm__ volatile(
            "movq %2,%%mm0\n\tpinsrw $2,%k0,%%mm0\n\tpextrw $1,%%mm0,%k0\n\tpmovmskb %%mm0,%k1\n\tmovq %%mm0,%3\n\t"
            "movd %k0,%%mm2\n\tmovq %%mm2,%4\n\temms"
            : "+r"(g), "+r"(h), "+m"(a), "=m"(e), "=m"(d));
        feed64(g); feed64(h); feed64(e); feed64(d);
        memset(buf, 0x11, sizeof buf);
        __asm__ volatile("movq %0,%%mm0\n\tmovq %1,%%mm1\n\tmaskmovq %%mm1,%%mm0\n\tmovntq %%mm0,9(%%rdi)\n\tmovd %%mm1,18(%%rdi)\n\temms"
                         : : "m"(A[i].q[1]), "m"(B[i].q[1]), "D"(buf) : "memory");
        feed(buf, sizeof buf);
    }
    set_mxcsr(0x1f80);
    report("mmx convert/move");
}

int main(int argc, char **argv)
{
    int i;
    (void)argv;
    verbose = argc > 1;
    for (i = 0; i < N; i++) {
        A[i] = input(i);
        B[i] = input(i / 5 * 5 + (i % 5));
    }
#define X(n) run(#n, r_##n, m_##n);
    ALL_OPS
#undef X
#define C(p) run("cmpps " #p, r_cmpps##p, m_cmpps##p); run("cmppd " #p, r_cmppd##p, m_cmppd##p); \
    run("cmpss " #p, r_cmpss##p, m_cmpss##p); run("cmpsd " #p, r_cmpsd##p, m_cmpsd##p);
    C(0) C(1) C(2) C(3) C(4) C(5) C(6) C(7)
#define S(i) run("shufps " #i, r_shufps##i, m_shufps##i); run("shufpd " #i, r_shufpd##i, m_shufpd##i); \
    run("pshufd " #i, r_pshufd##i, m_pshufd##i); run("pshuflw " #i, r_pshuflw##i, m_pshuflw##i); \
    run("pshufhw " #i, r_pshufhw##i, m_pshufhw##i);
    S(0) S(1) S(0x1b) S(0x4e) S(0xb1) S(0xff)
    SHIFTS(0); SHIFTS(1); SHIFTS(7); SHIFTS(15); SHIFTS(16); SHIFTS(31); SHIFTS(33); SHIFTS(64); SHIFTS(255);
    shift_reg();
    TO_GPR("cvtss2si r32", "cvtss2si", "k");
    TO_GPR("cvtss2si r64", "cvtss2si", "q");
    TO_GPR("cvttss2si r32", "cvttss2si", "k");
    TO_GPR("cvttss2si r64", "cvttss2si", "q");
    TO_GPR("cvtsd2si r32", "cvtsd2si", "k");
    TO_GPR("cvtsd2si r64", "cvtsd2si", "q");
    TO_GPR("cvttsd2si r32", "cvttsd2si", "k");
    TO_GPR("cvttsd2si r64", "cvttsd2si", "q");
    TO_GPR_MEM("cvtss2si m", "cvtss2si", "k");
    TO_GPR_MEM("cvttsd2si m", "cvttsd2si", "q");
    FROM_GPR("cvtsi2ss r32", "cvtsi2ssl", "k");
    FROM_GPR("cvtsi2ss r64", "cvtsi2ssq", "q");
    FROM_GPR("cvtsi2sd r32", "cvtsi2sdl", "k");
    FROM_GPR("cvtsi2sd r64", "cvtsi2sdq", "q");
    COMI(comiss); COMI(ucomiss); COMI(comisd); COMI(ucomisd);
    moves();
    extract_insert();
    mmx();
    return 0;
}
