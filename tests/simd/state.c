/* YMM state: CPUID/XGETBV, XSAVE/XRSTOR, fork, threads, signal frames and a gather that resumes after
   a fault. Every line must be the same natively and under TigrUniversal, so it prints checks, not
   machine-specific values. */
#define _GNU_SOURCE
#include <cpuid.h>
#include <immintrin.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <ucontext.h>
#include <unistd.h>

typedef struct { uint8_t b[16][32]; } __attribute__((aligned(32))) Regs;

#define LOADS "vmovdqa 0(%%rbx),%%ymm0; vmovdqa 32(%%rbx),%%ymm1; vmovdqa 64(%%rbx),%%ymm2; vmovdqa 96(%%rbx),%%ymm3;" \
    "vmovdqa 128(%%rbx),%%ymm4; vmovdqa 160(%%rbx),%%ymm5; vmovdqa 192(%%rbx),%%ymm6; vmovdqa 224(%%rbx),%%ymm7;" \
    "vmovdqa 256(%%rbx),%%ymm8; vmovdqa 288(%%rbx),%%ymm9; vmovdqa 320(%%rbx),%%ymm10; vmovdqa 352(%%rbx),%%ymm11;" \
    "vmovdqa 384(%%rbx),%%ymm12; vmovdqa 416(%%rbx),%%ymm13; vmovdqa 448(%%rbx),%%ymm14; vmovdqa 480(%%rbx),%%ymm15;"
#define STORES "vmovdqa %%ymm0,0(%%r12); vmovdqa %%ymm1,32(%%r12); vmovdqa %%ymm2,64(%%r12); vmovdqa %%ymm3,96(%%r12);" \
    "vmovdqa %%ymm4,128(%%r12); vmovdqa %%ymm5,160(%%r12); vmovdqa %%ymm6,192(%%r12); vmovdqa %%ymm7,224(%%r12);" \
    "vmovdqa %%ymm8,256(%%r12); vmovdqa %%ymm9,288(%%r12); vmovdqa %%ymm10,320(%%r12); vmovdqa %%ymm11,352(%%r12);" \
    "vmovdqa %%ymm12,384(%%r12); vmovdqa %%ymm13,416(%%r12); vmovdqa %%ymm14,448(%%r12); vmovdqa %%ymm15,480(%%r12);"
#define CLOBBERS "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", \
    "xmm11", "xmm12", "xmm13", "xmm14", "xmm15"

static void fill(Regs *r, unsigned s)
{
    int i, k;
    for (i = 0; i < 16; i++)
        for (k = 0; k < 32; k++) r->b[i][k] = (uint8_t)(s * 31 + i * 17 + k * 3 + 1);
}

/* Load all sixteen registers, make a system call without touching them, store them again. */
static long held_syscall(const Regs *in, Regs *out, long nr, long a1, long a2, long a3)
{
    long ret;
    register long r10 __asm__("r10") = 0;
    register Regs *r12 __asm__("r12") = out;
    __asm__ volatile(LOADS "syscall;" STORES
                     : "=a"(ret)
                     : "a"(nr), "D"(a1), "S"(a2), "d"(a3), "r"(r10), "b"(in), "r"(r12)
                     : "rcx", "r11", "memory", CLOBBERS);
    return ret;
}
#undef LOADS
#undef STORES
#define L(i, o) "vmovdqa " #o "(%[in]),%%ymm" #i ";"
#define S(i, o) "vmovdqa %%ymm" #i "," #o "(%[out]);"
#define EACH(X) X(0, 0) X(1, 32) X(2, 64) X(3, 96) X(4, 128) X(5, 160) X(6, 192) X(7, 224) X(8, 256) \
    X(9, 288) X(10, 320) X(11, 352) X(12, 384) X(13, 416) X(14, 448) X(15, 480)

static void check(const char *name, int ok)
{
    printf("%-34s %s\n", name, ok ? "ok" : "BAD");
}

__attribute__((noinline)) static void features(void)
{
    unsigned a, b, c, d, lo, hi;
    __cpuid_count(1, 0, a, b, c, d);
    check("cpuid sse3 ssse3 sse4 popcnt", (c & 1) && (c >> 9 & 1) && (c >> 19 & 1) && (c >> 20 & 1) && (c >> 23 & 1));
    check("cpuid fma movbe f16c avx", (c >> 12 & 1) && (c >> 22 & 1) && (c >> 29 & 1) && (c >> 28 & 1));
    check("cpuid xsave osxsave", (c >> 26 & 1) && (c >> 27 & 1));
    __cpuid_count(7, 0, a, b, c, d);
    check("cpuid bmi1 avx2 bmi2", (b >> 3 & 1) && (b >> 5 & 1) && (b >> 8 & 1));
    __cpuid_count(0x80000001, 0, a, b, c, d);
    check("cpuid lzcnt", c >> 5 & 1);
    __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
    check("xgetbv x87 sse avx", (lo & 7) == 7);
    __cpuid_count(13, 0, a, b, c, d);
    check("cpuid xsave leaf", (a & 7) == 7 && b >= 832 && c >= b);
    __cpuid_count(13, 2, a, b, c, d);
    check("cpuid ymm component", a == 256 && b == 576);
    check("builtin cpu supports", __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma")
          && __builtin_cpu_supports("bmi2"));
}

static uint8_t area[8192] __attribute__((aligned(64)));

__attribute__((noinline)) static void xsave(void)
{
    Regs in, out;
    uint32_t csr = 0x5f80, got;
    uint64_t bv;
    int i, ok;
    fill(&in, 5);
    memset(area, 0, sizeof area);
    __asm__ volatile(EACH(L) "ldmxcsr %[csr]; xsave64 (%[a]); vzeroall; ldmxcsr %[def];"
                     : : [in] "r"(&in), [a] "r"(area), [csr] "m"(csr), [def] "m"((uint32_t){0x1f80}),
                         "a"(7), "d"(0) : "memory", CLOBBERS);
    memcpy(&bv, area + 512, 8);
    check("xsave state bits", (bv & 6) == 6);
    ok = 1;
    for (i = 0; i < 16; i++) {
        if (memcmp(area + 160 + 16 * i, in.b[i], 16)) ok = 0;
        if (memcmp(area + 576 + 16 * i, in.b[i] + 16, 16)) ok = 0;
    }
    check("xsave xmm and ymm layout", ok);
    memcpy(&got, area + 24, 4);
    check("xsave mxcsr", got == 0x5f80);
    __asm__ volatile("xrstor64 (%[a]);" EACH(S) "stmxcsr %[got]; ldmxcsr %[def];"
                     : [got] "=m"(got) : [out] "r"(&out), [a] "r"(area), [def] "m"((uint32_t){0x1f80}),
                       "a"(7), "d"(0) : "memory", CLOBBERS);
    check("xrstor restores ymm", !memcmp(&in, &out, sizeof in));
    check("xrstor restores mxcsr", got == 0x5f80);
    /* XSTATE_BV without AVX: the upper halves go to their initial value */
    bv &= ~4ull;
    memcpy(area + 512, &bv, 8);
    __asm__ volatile(EACH(L) "xrstor64 (%[a]);" EACH(S) "ldmxcsr %[def]; vzeroupper;"
                     : : [in] "r"(&in), [out] "r"(&out), [a] "r"(area), [def] "m"((uint32_t){0x1f80}),
                         "a"(7), "d"(0) : "memory", CLOBBERS);
    ok = 1;
    for (i = 0; i < 16; i++) {
        uint8_t zero[16] = {0};
        if (memcmp(out.b[i], in.b[i], 16) || memcmp(out.b[i] + 16, zero, 16)) ok = 0;
    }
    check("xrstor initialises absent ymm", ok);
    /* a component left out of the request keeps its value */
    memset(area, 0, sizeof area);
    __asm__ volatile(EACH(L) "xsave64 (%[a]);" : : [in] "r"(&in), [a] "r"(area), "a"(2), "d"(0) : "memory", CLOBBERS);
    ok = 1;
    for (i = 0; i < 256; i++) if (area[576 + i]) ok = 0;
    check("xsave requested components only", ok);
}

__attribute__((noinline)) static void forks(void)
{
    Regs in, out;
    int status = 0;
    fill(&in, 9);
    long pid = held_syscall(&in, &out, SYS_fork, 0, 0, 0);
    if (pid == 0) _exit(memcmp(&in, &out, sizeof in) ? 1 : 0);
    check("fork parent keeps ymm", !memcmp(&in, &out, sizeof in));
    waitpid((pid_t)pid, &status, 0);
    check("fork child inherits ymm", WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void *worker(void *arg)
{
    Regs in, out;
    long id = (long)arg, bad = 0;
    int i;
    for (i = 0; i < 300; i++) {
        fill(&in, (unsigned)(id * 1000 + i));
        held_syscall(&in, &out, SYS_sched_yield, 0, 0, 0);
        if (memcmp(&in, &out, sizeof in)) bad++;
    }
    return (void *)bad;
}

__attribute__((noinline)) static void threads(void)
{
    pthread_t t[4];
    long i, bad = 0;
    for (i = 0; i < 4; i++) pthread_create(&t[i], 0, worker, (void *)(i + 1));
    for (i = 0; i < 4; i++) {
        void *r;
        pthread_join(t[i], &r);
        bad += (long)r;
    }
    check("threads keep their ymm", bad == 0);
}

static volatile int seen_magic, seen_values, seen_flags, seen_init, seen_end;
static Regs expect;

__attribute__((target("avx2"))) static void on_usr1(int sig, siginfo_t *si, void *uc_)
{
    uint8_t entry[32] __attribute__((aligned(32)));
    uint32_t csr;
    __asm__ volatile("vmovdqa %%ymm7, %0; stmxcsr %1" : "=m"(entry), "=m"(csr));
    ucontext_t *uc = uc_;
    uint8_t *fp = (uint8_t *)uc->uc_mcontext.fpregs;
    uint32_t magic, size, magic2;
    uint64_t features;
    int i, ok = 1;
    for (i = 0; i < 32; i++) if (entry[i]) ok = 0;
    seen_init = ok && csr == 0x1f80;
    memcpy(&magic, fp + 464, 4);
    memcpy(&features, fp + 472, 8);
    memcpy(&size, fp + 480, 4);
    seen_magic = magic == 0x46505853u && (features & 7) == 7 && size >= 832;
    seen_flags = uc->uc_flags & 1;
    if (!seen_magic) return;
    memcpy(&magic2, fp + size, 4);
    seen_end = magic2 == 0x46505845u;
    ok = 1;
    for (i = 0; i < 16; i++) {
        if (memcmp(fp + 160 + 16 * i, expect.b[i], 16)) ok = 0;
        if (memcmp(fp + 576 + 16 * i, expect.b[i] + 16, 16)) ok = 0;
    }
    seen_values = ok;
    /* edit one upper half in the saved context, then trash every register */
    for (i = 0; i < 16; i++) fp[576 + 16 * 3 + i] = (uint8_t)(200 + i);
    __asm__ volatile("vpcmpeqd %%ymm0,%%ymm0,%%ymm0; vmovdqa %%ymm0,%%ymm3; vmovdqa %%ymm0,%%ymm7;"
                     "vmovdqa %%ymm0,%%ymm12; vmovdqa %%ymm0,%%ymm15" : : : CLOBBERS);
}

__attribute__((noinline)) static void signals(void)
{
    struct sigaction sa;
    Regs out;
    int i;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_usr1;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGUSR1, &sa, 0);
    fill(&expect, 13);
    held_syscall(&expect, &out, SYS_tgkill, getpid(), syscall(SYS_gettid), SIGUSR1);
    check("handler starts with clean state", seen_init);
    check("signal frame xstate header", seen_magic && seen_end && seen_flags);
    check("signal frame holds ymm", seen_values);
    for (i = 0; i < 16; i++) expect.b[3][16 + i] = (uint8_t)(200 + i);
    check("sigreturn restores edited ymm", !memcmp(&expect, &out, sizeof out));
}

static uint8_t *guard;
static uint32_t at_fault_dest[8], at_fault_mask[8];
static volatile int faults;

static void on_segv(int sig, siginfo_t *si, void *uc_)
{
    ucontext_t *uc = uc_;
    uint8_t *fp = (uint8_t *)uc->uc_mcontext.fpregs;
    memcpy(at_fault_dest, fp + 160 + 16 * 1, 16);
    memcpy(at_fault_dest + 4, fp + 576 + 16 * 1, 16);
    memcpy(at_fault_mask, fp + 160 + 16 * 2, 16);
    memcpy(at_fault_mask + 4, fp + 576 + 16 * 2, 16);
    faults++;
    mprotect(guard, 4096, PROT_READ);
}

__attribute__((noinline)) static void gather_restart(void)
{
    uint8_t *m = mmap(0, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    struct sigaction sa;
    uint32_t out[8], mask_out[8], dest[8], mask[8], idx[8];
    int i, k, ok = 1;
    for (i = 0; i < 2048; i++) ((uint32_t *)m)[i] = 0x10000u + i;
    guard = m + 4096;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_segv;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, 0);
    for (i = 0; i < 9; i++) {
        mprotect(guard, 4096, PROT_NONE);
        for (k = 0; k < 8; k++) {
            idx[k] = (uint32_t)(1024 - i + k);      /* the first i elements are below the guard */
            mask[k] = k == 2 ? 0u : 0x80000001u;
            dest[k] = 0xabc00000u + k;
        }
        faults = 0;
        {
            register __m256i d __asm__("ymm1") = _mm256_loadu_si256((const __m256i *)dest);
            register __m256i vm __asm__("ymm2") = _mm256_loadu_si256((const __m256i *)mask);
            register __m256i ix __asm__("ymm3") = _mm256_loadu_si256((const __m256i *)idx);
            __asm__ volatile("vpgatherdd %1, (%3,%2,4), %0" : "+x"(d), "+x"(vm) : "x"(ix), "r"(m) : "memory");
            _mm256_storeu_si256((__m256i *)out, d);
            _mm256_storeu_si256((__m256i *)mask_out, vm);
        }
        for (k = 0; k < 8; k++) {
            uint32_t want = k == 2 ? dest[k] : 0x10000u + idx[k];
            if (out[k] != want || mask_out[k]) ok = 0;
        }
        if (i < 8 && !(i == 2)) {
            int first = i;                          /* the first faulting element */
            if (first == 2) first = 3;
            if (faults != 1) ok = 0;
            for (k = 0; k < 8; k++) {
                uint32_t want_d = (k < first && k != 2) ? 0x10000u + idx[k] : dest[k];
                uint32_t want_m = (k < first) ? 0u : mask[k] ? 0xffffffffu : 0u;
                if (at_fault_dest[k] != want_d || at_fault_mask[k] != want_m) ok = 0;
            }
        }
    }
    check("gather faults and resumes", ok);
    signal(SIGSEGV, SIG_DFL);
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    features();
    xsave();
    forks();
    threads();
    signals();
    gather_restart();
    return 0;
}
