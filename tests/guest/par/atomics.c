/* Every kind of LOCKed instruction from many threads at once: a lost update shows in a total.
   Inline assembly, so the instructions are the ones named whatever the compiler would choose. */
#include "../threads/common.h"

#define THREADS 8
#define ROUNDS 40000

static uint64_t add64, inc64, xadd64, cas64, sub64, orbits, andbits, xorbits, locked_plain;
static uint32_t add32, spin;
static uint16_t add16;
static uint8_t add8;
static uint64_t bts_words[THREADS * ROUNDS / 64 + 1];
static struct __attribute__((aligned(16))) { uint64_t lo, hi; } pair;
static uint64_t not64 = 5, neg64 = 7, bts_clash;
/* Across a cache line, and across a page. */
static unsigned char split[8192] __attribute__((aligned(4096)));

static int cas16(uint64_t *lo, uint64_t *hi, uint64_t new_lo, uint64_t new_hi) {
    unsigned char done;
    __asm__ __volatile__("lock cmpxchg16b %1; sete %0"
        : "=q"(done), "+m"(pair), "+a"(*lo), "+d"(*hi)
        : "b"(new_lo), "c"(new_hi) : "cc", "memory");
    return done;
}

static void *work(void *arg) {
    long me = (long)arg;
    uint64_t bit = 1ULL << me;
    for (long i = 0; i < ROUNDS; i++) {
        __asm__ __volatile__("lock addq $3, %0" : "+m"(add64) :: "cc");
        __asm__ __volatile__("lock addl $1, %0" : "+m"(add32) :: "cc");
        __asm__ __volatile__("lock addw $1, %0" : "+m"(add16) :: "cc");
        __asm__ __volatile__("lock addb $1, %0" : "+m"(add8) :: "cc");
        __asm__ __volatile__("lock subq %1, %0" : "+m"(sub64) : "r"((uint64_t)me) : "cc");
        __asm__ __volatile__("lock incq %0" : "+m"(inc64) :: "cc");
        uint64_t one = 1;
        __asm__ __volatile__("lock xaddq %0, %1" : "+r"(one), "+m"(xadd64) :: "cc");
        uint64_t seen = cas64, want;
        do { want = seen + 1; } while (!__atomic_compare_exchange_n(&cas64, &seen, want, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
        /* Each thread toggles its own bit of a shared word. */
        __asm__ __volatile__("lock orq %1, %0" : "+m"(orbits) : "r"(bit) : "cc");
        __asm__ __volatile__("lock andq %1, %0" : "+m"(andbits) : "r"(~bit) : "cc");
        __asm__ __volatile__("lock xorq %1, %0" : "+m"(xorbits) : "r"(bit) : "cc");
        /* A spinlock of XCHG, which locks without the prefix. */
        uint32_t got = 1;
        for (;;) {
            __asm__ __volatile__("xchgl %0, %1" : "+r"(got), "+m"(spin) :: "memory");
            if (!got) break;
            while (__atomic_load_n(&spin, __ATOMIC_RELAXED)) __asm__ __volatile__("pause");
            got = 1;
        }
        locked_plain++;
        __atomic_store_n(&spin, 0, __ATOMIC_RELEASE);
        __asm__ __volatile__("lock addq $1, %0" : "+m"(*(uint64_t *)(split + 60)) :: "cc");
        if (i % 16 == 0)
            __asm__ __volatile__("lock addq $1, %0" : "+m"(*(uint64_t *)(split + 4092)) :: "cc");
        if (i % 4 == 0) {
            unsigned char was;
            uint64_t index = (uint64_t)(me * ROUNDS + i);
            __asm__ __volatile__("lock btsq %2, %0; setc %1" : "+m"(bts_words[index / 64]), "=q"(was) : "r"(index % 64) : "cc");
            if (was) __atomic_fetch_add(&bts_clash, 1, __ATOMIC_SEQ_CST);
            uint64_t lo = 0, hi = 0;
            while (!cas16(&lo, &hi, lo + 1, hi + 2)) { }
        }
        if (i % 8 == 0) {
            /* An even number of each in all, so both words end as they began. */
            __asm__ __volatile__("lock notq %0" : "+m"(not64));
            __asm__ __volatile__("lock negq %0" : "+m"(neg64) :: "cc");
        }
    }
    return NULL;
}

int main(void) {
    pthread_t t[THREADS];
    andbits = ~0ULL;
    for (long i = 0; i < THREADS; i++) OK(pthread_create(&t[i], NULL, work, (void *)i));
    for (int i = 0; i < THREADS; i++) OK(pthread_join(t[i], NULL));
    uint64_t marked = 0;
    for (size_t i = 0; i < sizeof bts_words / sizeof *bts_words; i++) marked += __builtin_popcountll(bts_words[i]);
    printf("add %llu %u %u %u sub %lld\n", (unsigned long long)add64, add32, add16, add8, (long long)sub64);
    printf("inc %llu xadd %llu cas %llu locked %llu\n", (unsigned long long)inc64, (unsigned long long)xadd64,
           (unsigned long long)cas64, (unsigned long long)locked_plain);
    printf("bits %llx %llx %llx\n", (unsigned long long)orbits, (unsigned long long)andbits, (unsigned long long)xorbits);
    printf("split %llu %llu\n", (unsigned long long)*(uint64_t *)(split + 60), (unsigned long long)*(uint64_t *)(split + 4092));
    printf("bts %llu clash %llu pair %llu %llu not %llu neg %llu\n", (unsigned long long)marked, (unsigned long long)bts_clash,
           (unsigned long long)pair.lo, (unsigned long long)pair.hi, (unsigned long long)not64, (unsigned long long)neg64);
    return 0;
}
