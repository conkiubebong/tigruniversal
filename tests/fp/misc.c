/* Integer instructions added with the FP work, and CPUID consistency. CPUID reports the emulated
   processor, so only facts true on both sides are printed. */
#include <cpuid.h>
#include "fpcommon.h"

int main(void)
{
    static unsigned char table[256];
    static uint64_t mem8[2] __attribute__((aligned(16)));
    unsigned a, b, c, d;
    int i;
    uint64_t t0, t1;

    __cpuid(1, a, b, c, d);
    printf("cpuid fpu %d tsc %d cx8 %d cmov %d mmx %d fxsr %d sse %d sse2 %d cx16 %d\n", d & 1, d >> 4 & 1, d >> 8 & 1,
           d >> 15 & 1, d >> 23 & 1, d >> 24 & 1, d >> 25 & 1, d >> 26 & 1, c >> 13 & 1);
    printf("builtin sse2 %d\n", !!__builtin_cpu_supports("sse2"));

    start();
    for (i = 0; i < 256; i++) table[i] = (unsigned char)(i * 37 + 11);
    for (i = 0; i < 300; i++) {
        uint64_t lo = rnd() & 3, hi = rnd() & 3, nlo = rnd(), nhi = rnd(), ax, dx, rax = rnd();
        uint8_t z;
        mem8[0] = rnd() & 3;
        mem8[1] = rnd() & 3;
        ax = lo;
        dx = hi;
        __asm__ volatile("lock cmpxchg16b %1\n\tsete %0" : "=q"(z), "+m"(mem8), "+a"(ax), "+d"(dx) : "b"(nlo), "c"(nhi) : "cc");
        feed64(z); feed64(ax); feed64(dx); feed(mem8, 16);
        mem8[0] = (rnd() & 3) | ((rnd() & 3) << 32);
        ax = lo | 0xffffffff00000000ull;
        dx = hi | 0xffffffff00000000ull;
        __asm__ volatile("lock cmpxchg8b %1\n\tsete %0" : "=q"(z), "+m"(mem8[0]), "+a"(ax), "+d"(dx) : "b"(nlo), "c"(nhi) : "cc");
        feed64(z); feed64(ax); feed64(dx); feed(mem8, 16);
        __asm__ volatile("xlatb" : "+a"(rax) : "b"(table));
        feed64(rax);
    }
    report("cmpxchg/xlat");
    __asm__ volatile("rdtsc" : "=a"(a), "=d"(d));
    t0 = (uint64_t)d << 32 | a;
    for (i = 0; i < 1000; i++) __asm__ volatile("pause\n\tfwait\n\temms");
    __asm__ volatile("rdtsc" : "=a"(a), "=d"(d));
    t1 = (uint64_t)d << 32 | a;
    printf("tsc advances %d\n", t1 > t0);
    return 0;
}
