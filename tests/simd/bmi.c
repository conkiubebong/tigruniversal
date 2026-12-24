/* BMI1, BMI2, LZCNT, TZCNT and MOVBE in 32 and 64 bits (16 where it exists), register and memory
   sources, with the flags each instruction defines. */
#ifndef N
#define N 3000
#endif
#include "common.h"

static uint64_t val(void)
{
    uint64_t r = rnd();
    switch (r % 8) {
    case 0: return 0;
    case 1: return ~0ull;
    case 2: return 1ull << (r >> 8 & 63);
    case 3: return (r >> 8) % 140;
    case 4: return rnd() & rnd() & rnd();
    case 5: return rnd() >> (r >> 8 & 63);
    case 6: return 0x8000000080008000ull >> (r >> 8 & 31);
    default: return rnd();
    }
}

#define CF 0x001
#define PF 0x004
#define AF 0x010
#define ZF 0x040
#define SF 0x080
#define OF 0x800
#define ALL_FLAGS (CF | PF | AF | ZF | SF | OF)

/* The flags are first set to a known pattern (from `in`), so an instruction that must keep them is
   checked too. */
#define SETF "pushq %[in]; popfq; "
#define GETF "; pushfq; popq %[f]"

#define UN(insn, T, mask) do { \
        T r1 = (T)x, r2 = (T)y; uint64_t f1, f2; T m = (T)x; \
        __asm__ volatile(SETF insn " %[a], %[r]" GETF : [r] "+r"(r1), [f] "=r"(f1) \
                         : [a] "r"((T)x), [in] "r"(fin) : "cc"); \
        __asm__ volatile(SETF insn " %[a], %[r]" GETF : [r] "+r"(r2), [f] "=r"(f2) \
                         : [a] "m"(m), [in] "r"(fin) : "cc"); \
        feed64((uint64_t)r1); feed64((uint64_t)r2); feed64(f1 & (mask)); feed64(f2 & (mask)); \
    } while (0)

/* op src2/control, src1, dst: the first AT&T operand is a register (BZHI, BEXTR, SHLX...) */
#define BIN(insn, T, mask) do { \
        T r1, r2; uint64_t f1, f2; T m = (T)x; \
        __asm__ volatile(SETF insn " %[c], %[a], %[r]" GETF : [r] "=r"(r1), [f] "=r"(f1) \
                         : [c] "r"((T)y), [a] "r"((T)x), [in] "r"(fin) : "cc"); \
        __asm__ volatile(SETF insn " %[c], %[a], %[r]" GETF : [r] "=r"(r2), [f] "=r"(f2) \
                         : [c] "r"((T)z), [a] "m"(m), [in] "r"(fin) : "cc"); \
        feed64((uint64_t)r1); feed64((uint64_t)r2); feed64(f1 & (mask)); feed64(f2 & (mask)); \
    } while (0)

/* the first AT&T operand may be memory (ANDN, PDEP, PEXT) */
#define BINM(insn, T, mask) do { \
        T r1, r2; uint64_t f1, f2; T m = (T)z; \
        __asm__ volatile(SETF insn " %[c], %[a], %[r]" GETF : [r] "=r"(r1), [f] "=r"(f1) \
                         : [c] "r"((T)y), [a] "r"((T)x), [in] "r"(fin) : "cc"); \
        __asm__ volatile(SETF insn " %[c], %[a], %[r]" GETF : [r] "=r"(r2), [f] "=r"(f2) \
                         : [c] "m"(m), [a] "r"((T)x), [in] "r"(fin) : "cc"); \
        feed64((uint64_t)r1); feed64((uint64_t)r2); feed64(f1 & (mask)); feed64(f2 & (mask)); \
    } while (0)

#define RORX(T, k) do { \
        T r1, r2; uint64_t f1; T m = (T)y; \
        __asm__ volatile(SETF "rorx $" #k ", %[a], %[r]" GETF : [r] "=r"(r1), [f] "=r"(f1) \
                         : [a] "r"((T)x), [in] "r"(fin) : "cc"); \
        __asm__ volatile("rorx $" #k ", %[a], %[r]" : [r] "=r"(r2) : [a] "m"(m)); \
        feed64((uint64_t)r1); feed64((uint64_t)r2); feed64(f1 & ALL_FLAGS); \
    } while (0)

#define MULX(T) do { \
        T hi, lo, hi2, lo2, same; uint64_t f1; T m = (T)y; \
        __asm__ volatile(SETF "mulx %[a], %[lo], %[hi]" GETF : [hi] "=r"(hi), [lo] "=r"(lo), [f] "=r"(f1) \
                         : [a] "r"((T)y), "d"((T)x), [in] "r"(fin) : "cc"); \
        __asm__ volatile("mulx %[a], %[lo], %[hi]" : [hi] "=r"(hi2), [lo] "=r"(lo2) : [a] "m"(m), "d"((T)z)); \
        __asm__ volatile("mulx %[a], %[r], %[r]" : [r] "=r"(same) : [a] "r"((T)y), "d"((T)x)); \
        feed64(hi); feed64(lo); feed64(hi2); feed64(lo2); feed64(same); feed64(f1 & ALL_FLAGS); \
    } while (0)

#define MOVBE(T) do { \
        T r, m = (T)x, s; \
        __asm__ volatile("movbe %1, %0" : "=r"(r) : "m"(m)); \
        __asm__ volatile("movbe %1, %0" : "=m"(s) : "r"((T)y)); \
        feed64((uint64_t)r); feed64((uint64_t)s); \
    } while (0)

__attribute__((noinline)) static void group(int which, const char *name)
{
    int i;
    seed = 0x1234567890abcdefull + (uint64_t)which;
    start();
    for (i = 0; i < N; i++) {
        uint64_t x = val(), y = val(), z = val();
        uint64_t fin = 0x202 | (rnd() & ALL_FLAGS);
        switch (which) {
        case 0: BINM("andn", uint32_t, CF | ZF | SF | OF); BINM("andn", uint64_t, CF | ZF | SF | OF); break;
        case 1: UN("blsr", uint32_t, CF | ZF | SF | OF); UN("blsr", uint64_t, CF | ZF | SF | OF); break;
        case 2: UN("blsmsk", uint32_t, CF | ZF | SF | OF); UN("blsmsk", uint64_t, CF | ZF | SF | OF); break;
        case 3: UN("blsi", uint32_t, CF | ZF | SF | OF); UN("blsi", uint64_t, CF | ZF | SF | OF); break;
        case 4: BIN("bextr", uint32_t, CF | ZF | OF); BIN("bextr", uint64_t, CF | ZF | OF);
                y &= 0x7f7f; z &= 0x4f5f;
                BIN("bextr", uint32_t, CF | ZF | OF); BIN("bextr", uint64_t, CF | ZF | OF); break;
        case 5: BIN("bzhi", uint32_t, CF | ZF | SF | OF); BIN("bzhi", uint64_t, CF | ZF | SF | OF);
                y &= 0x7f; z &= 0x17f;
                BIN("bzhi", uint32_t, CF | ZF | SF | OF); BIN("bzhi", uint64_t, CF | ZF | SF | OF); break;
        case 6: BINM("pdep", uint32_t, ALL_FLAGS); BINM("pdep", uint64_t, ALL_FLAGS); break;
        case 7: BINM("pext", uint32_t, ALL_FLAGS); BINM("pext", uint64_t, ALL_FLAGS); break;
        case 8: BIN("shlx", uint32_t, ALL_FLAGS); BIN("shlx", uint64_t, ALL_FLAGS); break;
        case 9: BIN("shrx", uint32_t, ALL_FLAGS); BIN("shrx", uint64_t, ALL_FLAGS); break;
        case 10: BIN("sarx", uint32_t, ALL_FLAGS); BIN("sarx", uint64_t, ALL_FLAGS); break;
        case 11: RORX(uint32_t, 0); RORX(uint32_t, 7); RORX(uint32_t, 31); RORX(uint32_t, 33);
                 RORX(uint64_t, 0); RORX(uint64_t, 1); RORX(uint64_t, 32); RORX(uint64_t, 63);
                 RORX(uint64_t, 200); break;
        case 12: MULX(uint32_t); MULX(uint64_t); break;
        case 13: UN("tzcnt", uint16_t, CF | ZF); UN("tzcnt", uint32_t, CF | ZF); UN("tzcnt", uint64_t, CF | ZF); break;
        case 14: UN("lzcnt", uint16_t, CF | ZF); UN("lzcnt", uint32_t, CF | ZF); UN("lzcnt", uint64_t, CF | ZF); break;
        case 15: UN("popcnt", uint16_t, ALL_FLAGS); UN("popcnt", uint32_t, ALL_FLAGS); UN("popcnt", uint64_t, ALL_FLAGS); break;
        default: MOVBE(uint16_t); MOVBE(uint32_t); MOVBE(uint64_t); break;
        }
    }
    report(name);
}

int main(void)
{
    static const char *NAMES[] = {"andn", "blsr", "blsmsk", "blsi", "bextr", "bzhi", "pdep", "pext", "shlx",
                                  "shrx", "sarx", "rorx", "mulx", "tzcnt", "lzcnt", "popcnt", "movbe"};
    int k;
    for (k = 0; k < 17; k++) group(k, NAMES[k]);
    return 0;
}
