/* Every x87 instruction: the whole FPU state after each one must match the hardware. */
#include "fpcommon.h"

typedef struct {
    uint64_t m;
    uint16_t se;
    uint16_t pad[3];
} T;

static const T S[] = {
    {0, 0}, {0, 0x8000}, {0x8000000000000000ull, 0x3fff}, {0xc000000000000000ull, 0xbfff},
    {0x8000000000000000ull, 0x7fff}, {0x8000000000000000ull, 0xffff}, {0xc000000000000000ull, 0x7fff},
    {0x8000000000000001ull, 0x7fff}, {0xc000000000000123ull, 0xffff}, {1, 0x7fff}, {0, 0x7fff},
    {0x4000000000000000ull, 0x3fff}, {1, 0}, {0x7fffffffffffffffull, 0x8000}, {0x8000000000000000ull, 0},
    {0xffffffffffffffffull, 0x7ffe}, {0x8000000000000000ull, 1}, {0x8000000000000000ull, 0x401e},
    {0x8000000000000000ull, 0x403e}, {0x8000000000000000ull, 0xc03e}, {0x8000000000000000ull, 0x403f},
    {0x8000000000000000ull, 0x3ffe}, {0xa000000000000000ull, 0x4000}, {0xc90fdaa22168c235ull, 0x4000},
    {0xad78ebc5ac620000ull, 0x4041}, {0x8000000000000000ull, 0x5000}, {0xaaaaaaaaaaaaaaabull, 0x3ffd},
    {0xfffffffffffffffeull, 0x3ffe}, {0x8000000000000400ull, 0x3fff}, {0xffffff8000000000ull, 0x407e},
    {0xfffffffffffff800ull, 0xc3fe}, {0x8000000000000000ull, 0x3bcd},
};
#define NS ((int)COUNT(S))

static const uint16_t CW[] = {0x037f, 0x077f, 0x0b7f, 0x0f7f, 0x027f, 0x007f, 0x0c7f, 0x0a7f};
#define NCW ((int)COUNT(CW))

static unsigned char img[108] __attribute__((aligned(16)));

static void feed_state(void)
{
    memset(img + 12, 0, 12);   /* instruction and data pointers */
    img[24] = img[25] = 0;
    feed(img, 108);
}

static void pick(int i, T *a, T *b)
{
    if (i < NS * NS) {
        *a = S[i % NS];
        *b = S[i / NS];
    } else {
        a->m = rnd() | (rnd() & 3 ? 0x8000000000000000ull : 0);
        a->se = (uint16_t)((rnd() & 1) ? 0x3fff + (int)(rnd() % 140) - 70 : rnd());
        b->m = rnd() | (rnd() & 3 ? 0x8000000000000000ull : 0);
        b->se = (uint16_t)((rnd() & 1) ? 0x3fff + (int)(rnd() % 140) - 70 : rnd());
    }
}
#define NI (NS * NS + 400)

static void dump(const char *name, int cw, const T *a, const T *b)
{
    int k;
    printf("  %s cw %04x a %04x:%016llx b %04x:%016llx ->", name, cw, a->se, (unsigned long long)a->m,
           b->se, (unsigned long long)b->m);
    for (k = 0; k < 108; k++) printf("%s%02x", k == 4 || k == 8 || k == 28 || (k > 28 && (k - 28) % 10 == 0) ? " " : "", img[k]);
    printf("\n");
}

/* Two operands (st0 = a, st1 = b) with flags preset from `fl`. */
#define REG(name, insn) do { int c, i; start(); for (c = 0; c < NCW; c++) for (i = 0; i < NI; i += 1 + (c > 3) * 2) { \
    T a, b; uint64_t fl = (rnd() & 0x8d5) | 2, out; uint16_t cw = CW[c]; pick(i, &a, &b); \
    __asm__ volatile("fninit\n\tfldcw %3\n\tfldt %2\n\tfldt %1\n\tpushq %4\n\tpopfq\n\t" insn "\n\tpushfq\n\tpopq %0\n\tfnsave %5" \
                     : "=&r"(out) : "m"(a), "m"(b), "m"(cw), "r"(fl), "m"(img) : "cc", "memory"); \
    out &= 0x8d5; feed64(out); feed_state(); if (verbose) dump(name, cw, &a, &b); } report(name); } while (0)

/* The same with only `depth` registers loaded: stack underflow and overflow behaviour. */
#define DEPTH(name, insn) do { int d, k; start(); for (d = 0; d <= 8; d++) { uint64_t out; \
    __asm__ volatile("fninit"); for (k = 0; k < d; k++) __asm__ volatile("fldt %0" : : "m"(S[2 + k])); \
    __asm__ volatile("mov $0x246, %%eax\n\tpushq %%rax\n\tpopfq\n\t" insn "\n\tfnstsw %%ax\n\tmovzwl %%ax,%%eax\n\tfnsave %1" \
                     : "=&a"(out) : "m"(img) : "cc", "memory"); \
    feed64(out); feed_state(); } report("depth " name); } while (0)

#define BOTH(name, insn) do { REG(name, insn); DEPTH(name, insn); } while (0)

/* Memory source operand of each size. */
#define MEMSRC(name, insn, type, expr) do { int c, i; start(); for (c = 0; c < 4; c++) for (i = 0; i < NI; i += 3) { \
    T a, b; type x; uint16_t cw = CW[c]; uint64_t q; pick(i, &a, &b); q = b.m; (void)q; x = expr; \
    __asm__ volatile("fninit\n\tfldcw %2\n\tfldt %0\n\t" insn " %1\n\tfnsave %3" \
                     : : "m"(a), "m"(x), "m"(cw), "m"(img) : "memory"); \
    feed_state(); } report(name); } while (0)

static float as_float(int i, uint64_t q) { V v; v.d[0] = i & 1 ? F32[i % COUNT(F32)] : (uint32_t)q; return v.f[0]; }
static double as_double(int i, uint64_t q) { V v; v.q[0] = i & 1 ? F64[i % COUNT(F64)] : q; return v.g[0]; }

#define ARITH(op) \
    MEMSRC("f" #op " m32", "f" #op "s", float, as_float(i, q)); \
    MEMSRC("f" #op " m64", "f" #op "l", double, as_double(i, q)); \
    MEMSRC("fi" #op " m16", "fi" #op "s", int16_t, (int16_t)(i % 7 == 0 ? 0 : q)); \
    MEMSRC("fi" #op " m32", "fi" #op "l", int32_t, (int32_t)(i % 7 == 0 ? 0 : q))

/* Stores: destination bytes and state; the canary shows the width written. */
#define STORE(name, insn) do { int c, i; start(); for (c = 0; c < 4; c++) for (i = 0; i < NI; i++) { \
    T a, b; uint16_t cw = CW[c]; unsigned char out[16]; pick(i, &a, &b); \
    if (i % 3 == 2) { a.se = (uint16_t)(0x3fff + (int)(rnd() % 68) - 2 + (rnd() & 1) * 0x8000); a.m = rnd() | 0x8000000000000000ull; } \
    memset(out, 0x77, sizeof out); \
    __asm__ volatile("fninit\n\tfldcw %1\n\tfldt %0\n\t" insn " %2\n\tfnsave %3" \
                     : : "m"(a), "m"(cw), "m"(out), "m"(img) : "memory"); \
    feed(out, 16); feed_state(); \
    if (verbose) { int k; dump(name, cw, &a, &b); printf("  mem "); for (k = 0; k < 16; k++) printf("%02x", out[k]); printf("\n"); } \
    } report(name); } while (0)

static void env_tests(void)
{
    int i, c;
    unsigned char env[28], full[108], fx[512] __attribute__((aligned(16)));
    start();
    for (i = 0; i < 200; i++) {
        T a, b;
        uint16_t cw = CW[i % NCW], got, sw;
        pick(i * 7, &a, &b);
        memset(env, 0, sizeof env);
        __asm__ volatile("fninit\n\tfldcw %3\n\tfldt %1\n\tfldt %0\n\tfdivp\n\tfldln2\n\tfnstenv %4\n\tfnstcw %2\n\tfnstsw %5\n\tfwait"
                         : : "m"(a), "m"(b), "m"(got), "m"(cw), "m"(env), "m"(sw) : "memory");
        memset(env + 12, 0, 14);
        feed(env, 28);
        feed(&got, 2);
        feed(&sw, 2);
        /* Edit the environment: rounding, flags, TOP and the tags, then look again. */
        env[1] = (unsigned char)((env[1] & 0xf3) | ((i % 4) << 2));
        env[5] = (unsigned char)((env[5] & 0xc7) | ((i % 8) << 3));
        env[4] = (unsigned char)(rnd() & 0x3f);
        env[8] = (unsigned char)rnd();
        env[9] = (unsigned char)rnd();
        env[0] = 0x3f | (unsigned char)(rnd() & 0xc0);
        __asm__ volatile("fldenv %0\n\tfnsave %1" : : "m"(env), "m"(img) : "memory");
        feed_state();
        memcpy(full, img, 108);
        __asm__ volatile("frstor %0\n\tfaddp\n\tfnclex\n\tfnstsw %1\n\tfnsave %2" : : "m"(full), "m"(sw), "m"(img) : "memory");
        feed(&sw, 2);
        feed_state();
        __asm__ volatile("frstor %0\n\tfninit\n\tfnsave %1" : : "m"(full), "m"(img) : "memory");
        feed_state();
        for (c = 0; c < 108; c++) full[c] = (unsigned char)rnd();
        full[0] |= 0x3f;                      /* keep exceptions masked */
        __asm__ volatile("frstor %0\n\tfnsave %1" : : "m"(full), "m"(img) : "memory");
        feed_state();
    }
    report("env/save/restore");
    start();
    for (i = 0; i < 200; i++) {
        T a, b;
        V x = input(i), y = input(i + 1), o1, o2;
        uint32_t mx = 0x1f80 | ((i % 4) << 13) | (i & 0x40), back;
        pick(i * 5, &a, &b);
        memset(fx, 0, sizeof fx);
        __asm__ volatile("fninit\n\tfldt %1\n\tfldt %0\n\tfsubp\n\tfldpi\n\tldmxcsr %3\n\tmovdqu %4,%%xmm0\n\tmovdqu %5,%%xmm15\n\t"
                         "fxsave64 %2\n\tfninit\n\tpxor %%xmm0,%%xmm0\n\tpxor %%xmm15,%%xmm15"
                         : : "m"(a), "m"(b), "m"(fx), "m"(mx), "m"(x), "m"(y) : "xmm0", "xmm15", "memory");
        memset(fx + 6, 0, 18);
        feed(fx, 32 + 128);
        feed(fx + 160, 16);
        feed(fx + 160 + 240, 16);
        __asm__ volatile("fxrstor64 %0\n\tmovdqu %%xmm0,%1\n\tmovdqu %%xmm15,%2\n\tstmxcsr %3\n\tfnsave %4"
                         : : "m"(fx), "m"(o1), "m"(o2), "m"(back), "m"(img) : "xmm0", "xmm15", "memory");
        feed(&o1, 16);
        feed(&o2, 16);
        feed(&back, 4);
        feed_state();
    }
    __asm__ volatile("ldmxcsr %0" : : "m"((uint32_t){0x1f80}));
    report("fxsave/fxrstor");
}

/* MMX registers alias the x87 stack. */
static void alias_tests(void)
{
    int i;
    start();
    for (i = 0; i < 100; i++) {
        T a, b;
        uint64_t m0, m7;
        pick(i * 11, &a, &b);
        __asm__ volatile("fninit\n\tfldt %0\n\tfldt %1\n\tmovq %%mm0,%2\n\tmovq %%mm7,%3\n\tfnsave %4"
                         : : "m"(a), "m"(b), "m"(m0), "m"(m7), "m"(img) : "memory");
        feed64(m0);
        feed64(m7);
        feed_state();
        __asm__ volatile("fninit\n\tfldt %0\n\tmovq %1,%%mm3\n\tfnsave %2" : : "m"(a), "m"(b.m), "m"(img) : "memory");
        feed_state();
        __asm__ volatile("fninit\n\tfldt %0\n\tmovq %1,%%mm5\n\temms\n\tfldt %0\n\tfnsave %2"
                         : : "m"(a), "m"(b.m), "m"(img) : "memory");
        feed_state();
    }
    report("mmx/x87 aliasing");
}

int main(int argc, char **argv)
{
    (void)argv;
    verbose = argc > 1;
    BOTH("fadd st,st1", "fadd %%st(1),%%st");
    BOTH("fadd st1,st", "fadd %%st,%%st(1)");
    BOTH("faddp", "faddp %%st,%%st(1)");
    BOTH("fmul st,st1", "fmul %%st(1),%%st");
    BOTH("fmul st1,st", "fmul %%st,%%st(1)");
    BOTH("fmulp", "fmulp %%st,%%st(1)");
    BOTH("fsub st,st1", "fsub %%st(1),%%st");
    BOTH("fsub st1,st", "fsub %%st,%%st(1)");
    BOTH("fsubr st,st1", "fsubr %%st(1),%%st");
    BOTH("fsubr st1,st", "fsubr %%st,%%st(1)");
    BOTH("fsubp", "fsubp %%st,%%st(1)");
    BOTH("fsubrp", "fsubrp %%st,%%st(1)");
    BOTH("fdiv st,st1", "fdiv %%st(1),%%st");
    BOTH("fdiv st1,st", "fdiv %%st,%%st(1)");
    BOTH("fdivr st,st1", "fdivr %%st(1),%%st");
    BOTH("fdivr st1,st", "fdivr %%st,%%st(1)");
    BOTH("fdivp", "fdivp %%st,%%st(1)");
    BOTH("fdivrp", "fdivrp %%st,%%st(1)");
    BOTH("fcom", "fcom %%st(1)");
    BOTH("fcomp", "fcomp %%st(1)");
    BOTH("fcompp", "fcompp");
    BOTH("fucom", "fucom %%st(1)");
    BOTH("fucomp", "fucomp %%st(1)");
    BOTH("fucompp", "fucompp");
    BOTH("fcomi", "fcomi %%st(1),%%st");
    BOTH("fcomip", "fcomip %%st(1),%%st");
    BOTH("fucomi", "fucomi %%st(1),%%st");
    BOTH("fucomip", "fucomip %%st(1),%%st");
    BOTH("fcmovb", "fcmovb %%st(1),%%st");
    BOTH("fcmove", "fcmove %%st(1),%%st");
    BOTH("fcmovbe", "fcmovbe %%st(1),%%st");
    BOTH("fcmovu", "fcmovu %%st(1),%%st");
    BOTH("fcmovnb", "fcmovnb %%st(1),%%st");
    BOTH("fcmovne", "fcmovne %%st(1),%%st");
    BOTH("fcmovnbe", "fcmovnbe %%st(1),%%st");
    BOTH("fcmovnu", "fcmovnu %%st(1),%%st");
    BOTH("fxch", "fxch %%st(1)");
    BOTH("fld st1", "fld %%st(1)");
    BOTH("fst st2", "fst %%st(2)");
    BOTH("fstp st2", "fstp %%st(2)");
    BOTH("ffree", "ffree %%st(1)");
    BOTH("fincstp", "fincstp");
    BOTH("fdecstp", "fdecstp");
    BOTH("fnop", "fnop");
    BOTH("fchs", "fchs");
    BOTH("fabs", "fabs");
    BOTH("ftst", "ftst");
    BOTH("fxam", "fxam");
    BOTH("fld1", "fld1");
    BOTH("fldl2t", "fldl2t");
    BOTH("fldl2e", "fldl2e");
    BOTH("fldpi", "fldpi");
    BOTH("fldlg2", "fldlg2");
    BOTH("fldln2", "fldln2");
    BOTH("fldz", "fldz");
    BOTH("f2xm1", "f2xm1");
    BOTH("fyl2x", "fyl2x");
    BOTH("fptan", "fptan");
    BOTH("fpatan", "fpatan");
    BOTH("fxtract", "fxtract");
    BOTH("fprem1", "fprem1");
    BOTH("fprem", "fprem");
    BOTH("fprem loop", "1: fprem\n\tfnstsw %%ax\n\ttestw $0x400,%%ax\n\tjnz 1b");
    BOTH("fyl2xp1", "fyl2xp1");
    BOTH("fsqrt", "fsqrt");
    BOTH("fsincos", "fsincos");
    BOTH("frndint", "frndint");
    BOTH("fscale", "fscale");
    BOTH("fsin", "fsin");
    BOTH("fcos", "fcos");
    DEPTH("fstpt", "sub $128,%%rsp\n\tfstpt (%%rsp)\n\tadd $128,%%rsp");

    ARITH(add); ARITH(mul); ARITH(sub); ARITH(subr); ARITH(div); ARITH(divr); ARITH(com); ARITH(comp);
    MEMSRC("flds", "flds", float, as_float(i, q));
    MEMSRC("fldl", "fldl", double, as_double(i, q));
    MEMSRC("fldt", "fldt", T, b);
    MEMSRC("filds", "filds", int16_t, (int16_t)q);
    MEMSRC("fildl", "fildl", int32_t, (int32_t)q);
    MEMSRC("fildll", "fildll", int64_t, (int64_t)(i % 5 == 0 ? 0x8000000000000000ull : q));
    MEMSRC("fbld", "fbld", T, b);

    STORE("fsts", "fsts");
    STORE("fstps", "fstps");
    STORE("fstl", "fstl");
    STORE("fstpl", "fstpl");
    STORE("fstpt", "fstpt");
    STORE("fists", "fists");
    STORE("fistps", "fistps");
    STORE("fistl", "fistl");
    STORE("fistpl", "fistpl");
    STORE("fistpll", "fistpll");
    STORE("fbstp", "fbstp");

    env_tests();
    alias_tests();
    return 0;
}
