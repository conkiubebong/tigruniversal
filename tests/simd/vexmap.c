/* Every VEX encoding in maps 1..3 (prefix, L, W, register or memory operand, vvvv used or 1111, each
   group extension), executed on fixed register values. One line per opcode: which forms fault and a
   hash of the state the others produce. The real CPU decides both.

   Left out: gathers and VEX AE (tested elsewhere or load MXCSR from memory), and the AES, carry-less
   multiply, VNNI-like and other extensions that CPUID does not report here. */
#define _GNU_SOURCE
#include <immintrin.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

typedef struct {
    uint8_t ymm[16][32];
    uint64_t rax, rcx, rdx, rbx, flags, mxcsr;
    uint8_t mem[64];
} __attribute__((aligned(32))) State;

static State in, out;
static uint8_t area[256] __attribute__((aligned(64)));

#define EACH(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14) X(15)
#define LOAD(i) "vmovdqa 32*" #i "(%%r12),%%ymm" #i ";"
#define SAVE(i) "vmovdqa %%ymm" #i ",32*" #i "(%%r13);"

static void run(const uint8_t *code, uint8_t *memory)
{
    register State *r12 __asm__("r12") = &in;
    register State *r13 __asm__("r13") = &out;
    register const uint8_t *r14 __asm__("r14") = code;
    register uint8_t *r15 __asm__("r15") = memory;
    __asm__ volatile(
        "sub $256, %%rsp;"
        EACH(LOAD)
        "ldmxcsr 552(%%r12);"
        "pushq 544(%%r12); popfq;"
        "mov 512(%%r12),%%rax; mov 520(%%r12),%%rcx; mov 528(%%r12),%%rdx; mov 536(%%r12),%%rbx;"
        "mov %%r15,%%rsi; mov %%r15,%%rdi;"
        "call *%%r14;"
        "pushfq; popq 544(%%r13);"
        "mov %%rax,512(%%r13); mov %%rcx,520(%%r13); mov %%rdx,528(%%r13); mov %%rbx,536(%%r13);"
        "stmxcsr 552(%%r13);"
        EACH(SAVE)
        "vzeroupper; add $256, %%rsp;"
        : : "r"(r12), "r"(r13), "r"(r14), "r"(r15)
        : "rax", "rcx", "rdx", "rbx", "rsi", "rdi", "memory", "cc",
          "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11",
          "xmm12", "xmm13", "xmm14", "xmm15");
}

static sigjmp_buf env;
static volatile int got;

static void on_signal(int sig, siginfo_t *si, void *uc)
{
    got = sig;
    siglongjmp(env, 1);
}

static uint64_t seed = 0x9e3779b97f4a7c15ull;
static uint64_t rnd(void)
{
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

static uint64_t fnv(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    while (n--) h = (h ^ *b++) * 1099511628211ull;
    return h;
}

static void init_in(void)
{
    static const uint32_t F[] = {0x3f800000, 0xc0200000, 0x00000001, 0x7f800000, 0x7fc00001, 0x4b000001, 0, 0x80000000};
    int i, k;
    for (i = 0; i < 16; i++)
        for (k = 0; k < 32; k += 4) {
            uint32_t v = (rnd() % 3 == 0) ? F[rnd() % 8] : (rnd() % 2 ? (uint32_t)rnd() : (uint32_t)(rnd() % 40));
            memcpy(&in.ymm[i][k], &v, 4);
        }
    in.rax = rnd();
    in.rcx = rnd() % 2 ? rnd() % 80 : rnd();
    in.rdx = rnd();
    in.rbx = rnd() % 2 ? (rnd() % 80) | (rnd() % 80) << 8 : rnd();
    in.flags = 0x202;
    in.mxcsr = 0x1f80;
}

static int skipped(int map, int op)
{
    if (map == 1) return op == 0xae;
    if (map == 2)
        return (op >= 0x90 && op <= 0x93)                 /* gathers */
            || (op >= 0x50 && op <= 0x53) || op == 0x72   /* VNNI, BF16 */
            || (op >= 0xb0 && op <= 0xb5) || op == 0xcb || op == 0xcc || op == 0xcd /* IFMA, NE-CONVERT, SHA512 */
            || (op >= 0xd2 && op <= 0xdf) || op == 0xcf   /* AES, SM, GFNI */
            || (op >= 0x49 && op <= 0x4f) || (op >= 0x5c && op <= 0x6f) || (op >= 0xe0 && op <= 0xef); /* AMX, CMPccXADD */
    return (op == 0x44) || op == 0xce || op == 0xcf || op == 0xdf || op == 0xde || (op >= 0x5c && op <= 0x5f)
        || (op >= 0x68 && op <= 0x7f) || op == 0x1d + 1000;   /* PCLMUL, GFNI, AES, SM, FMA4 */
}

static int has_imm(int map, int op)
{
    return map == 3 || (map == 1 && ((op >= 0x70 && op <= 0x73) || op == 0xc2 || (op >= 0xc4 && op <= 0xc6)));
}

static int is_group(int map, int op)
{
    return (map == 1 && op >= 0x71 && op <= 0x73) || (map == 2 && op == 0xf3);
}

/* The legacy encodings added with x86-64-v2: [66|F2|F3] [REX.W] 0F 38 xx, 0F 3A xx, and the SSE3 and
   bit-count opcodes of 0F. */
static void legacy(void)
{
    static const uint8_t PREFIX[4] = {0, 0x66, 0xf3, 0xf2};
    static const uint8_t ESC[3] = {0x38, 0x3a, 0};
    static const uint8_t PLAIN[] = {0x12, 0x16, 0x7c, 0x7d, 0xd0, 0xf0, 0xb8, 0xbc, 0xbd};
    size_t size = 1 << 20, used = 0;
    uint8_t *code = mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    static uint32_t at[3][256][16];
    int esc, op, v;

    for (esc = 0; esc < 3; esc++)
        for (op = 0; op < 256; op++)
            for (v = 0; v < 16; v++) {
                int pp = v & 3, w = v >> 2 & 1, mem = v >> 3 & 1;
                uint8_t *p = code + used;
                at[esc][op][v] = (uint32_t)used;
                if (pp) *p++ = PREFIX[pp];
                if (w) *p++ = 0x48;
                *p++ = 0x0f;
                if (ESC[esc]) *p++ = ESC[esc];
                *p++ = (uint8_t)op;
                *p++ = mem ? 0x16 : 0xd1;           /* reg 2; [rsi] or xmm1/ecx */
                if (esc == 1) *p++ = 0x1b;
                *p++ = 0xc3;
                used = (size_t)(p - code);
            }
    mprotect(code, size, PROT_READ | PROT_EXEC);

    for (esc = 0; esc < 3; esc++)
        for (op = 0; op < 256; op++) {
            char faults[16 * 2 + 1];
            int n = 0, ran = 0, shift;
            uint64_t h = 1469598103934665603ull;
            if (esc == 2 && !memchr(PLAIN, op, sizeof PLAIN)) continue;
            /* AES, PCLMULQDQ, SHA, GFNI, CET, ADX and the like are not reported by CPUID */
            if (esc == 0 && !(op <= 0x41 || op == 0xf0 || op == 0xf1)) continue;
            if (esc == 1 && !(op <= 0x22 || (op >= 0x40 && op <= 0x42) || (op >= 0x60 && op <= 0x63))) continue;
            seed = 0x9e3779b97f4a7c15ull + (uint64_t)esc * 256 + op;
            for (v = 0; v < 16; v++) {
                int pp = v & 3, w = v >> 2 & 1, mem = v >> 3 & 1, k;
                /* prefix combinations no compiler emits, where CPUs differ: F2 with BSF/BSR,
                   66 together with REX.W on MOVBE */
                if (esc == 2 && (op == 0xbc || op == 0xbd) && pp == 3) continue;
                if (esc == 0 && op >= 0xf0 && pp == 1 && w) continue;
                for (shift = 0; shift < 1 + mem; shift++) {
                    uint8_t *memory = area + 64 + 8 * shift;
                    char mark = '.';
                    init_in();
                    for (k = 0; k < 256; k += 4) {
                        uint32_t x = (uint32_t)(rnd() % 2 ? rnd() : rnd() % 50);
                        memcpy(area + k, &x, 4);
                    }
                    got = 0;
                    if (sigsetjmp(env, 1) == 0) {
                        uint64_t mask = 0x8d5;
                        run(code + at[esc][op][v], memory);
                        if (esc == 2 && (op == 0xbc || op == 0xbd) && pp == 2) mask = 0x41;
                        else if (esc == 2 && (op == 0xbc || op == 0xbd)) mask = 0x40;    /* BSF, BSR */
                        h = fnv(h, out.ymm, sizeof out.ymm);
                        h = fnv(h, &out.rax, 32);
                        uint64_t f = out.flags & mask, m = out.mxcsr;
                        h = fnv(h, &f, 8);
                        h = fnv(h, &m, 8);
                        h = fnv(h, area, sizeof area);
                        ran++;
                    } else {
                        mark = got == SIGILL ? 'u' : got == SIGSEGV ? 's' : got == SIGBUS ? 'b' : 'f';
                        _mm_setcsr(0x1f80);
                    }
                    faults[n++] = mark;
                }
            }
            faults[n] = 0;
            if (ran)
                printf("%s %02x %016llx %s\n", esc == 0 ? "38" : esc == 1 ? "3a" : "0f", op, (unsigned long long)h, faults);
        }
}

int main(void)
{
    size_t size = 1 << 22, used = 0;
    uint8_t *code = mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    static uint32_t at[3][256][4 * 2 * 2 * 2 * 2 * 8];
    int map, op, v, k;
    struct sigaction sa;

    for (map = 1; map <= 3; map++)
        for (op = 0; op < 256; op++) {
            int forms = is_group(map, op) ? 8 : 1;
            for (v = 0; v < 32 * forms; v++) {
                int pp = v & 3, l = v >> 2 & 1, w = v >> 3 & 1, mem = v >> 4 & 1, ext = v >> 5;
                int vv;
                for (vv = 0; vv < 2; vv++) {
                    int reg = is_group(map, op) ? ext : 2;
                    int vvvv = vv ? 3 : 0;
                    uint8_t *p = code + used;
                    at[map - 1][op][(v << 1) | vv] = (uint32_t)used;
                    *p++ = 0xc4;
                    *p++ = 0xe0 | map;
                    *p++ = (uint8_t)(w << 7 | (vvvv ^ 15) << 3 | l << 2 | pp);
                    *p++ = (uint8_t)op;
                    if (!(map == 1 && op == 0x77))
                        *p++ = (uint8_t)((mem ? 0x06 : 0xc1) | reg << 3);   /* [rsi] or xmm1/rcx */
                    if (has_imm(map, op))
                        *p++ = (op == 0x4a || op == 0x4b || op == 0x4c) && map == 3 ? 0x40 : 0x1b;
                    *p++ = 0xc3;
                    used = (size_t)(p - code);
                }
            }
        }
    mprotect(code, size, PROT_READ | PROT_EXEC);

    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_signal;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaction(SIGILL, &sa, 0);
    sigaction(SIGSEGV, &sa, 0);
    sigaction(SIGBUS, &sa, 0);
    sigaction(SIGFPE, &sa, 0);

    for (map = 1; map <= 3; map++)
        for (op = 0; op < 256; op++) {
            int forms = is_group(map, op) ? 8 : 1;
            char faults[32 * 8 * 2 * 2 + 1];
            int n = 0, ran = 0;
            uint64_t h = 1469598103934665603ull;
            if (skipped(map, op)) continue;
            seed = 0x9e3779b97f4a7c15ull + map * 256 + op;
            for (v = 0; v < 32 * forms; v++) {
                int mem = v >> 4 & 1;
                int vv, shift;
                for (vv = 0; vv < 2; vv++)
                    for (shift = 0; shift < 1 + mem; shift++) {
                        uint8_t *memory = area + 64 + 16 * shift;
                        char mark = '.';
                        init_in();
                        for (k = 0; k < 256; k += 4) {
                            uint32_t x = (uint32_t)(rnd() % 2 ? rnd() : rnd() % 50);
                            memcpy(area + k, &x, 4);
                        }
                        if (mem) memory = area + 64 + 16 * shift;
                        got = 0;
                        if (sigsetjmp(env, 1) == 0) {
                            unsigned flag_mask = 0x8d5;
                            run(code + at[map - 1][op][(v << 1) | vv], memory);
                            if (map == 2 && op >= 0xf2 && op <= 0xf7)
                                flag_mask = op == 0xf7 ? 0x841 : 0x8c1;
                            h = fnv(h, out.ymm, sizeof out.ymm);
                            h = fnv(h, &out.rax, 32);
                            uint64_t f = out.flags & flag_mask, m = out.mxcsr;
                            h = fnv(h, &f, 8);
                            h = fnv(h, &m, 8);
                            h = fnv(h, area, sizeof area);
                            ran++;
                        } else {
                            mark = got == SIGILL ? 'u' : got == SIGSEGV ? 's' : got == SIGBUS ? 'b' : 'f';
                            _mm_setcsr(0x1f80);
                        }
                        faults[n++] = mark;
                    }
            }
            faults[n] = 0;
            if (ran)
                printf("%d %02x %016llx %s\n", map, op, (unsigned long long)h, faults);
        }
    legacy();
    return 0;
}
