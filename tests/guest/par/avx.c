/* AVX2, FMA and BMI from several threads at once (x86-64-v3). Under --parallel the translated VEX
   code runs on several host threads and each guest thread must keep its own YMM state:
     compute  vector work on private data; gather and masked stores are interpreted on the program
              thread while translated code runs on the others
     pinned   all 16 YMM registers stay live in assembly across slice ends, host thread changes,
              sched_yield and a signal handler that overwrites every one of them
   The output is the same on every run and must equal the native one. */
#include "../threads/common.h"
#include <immintrin.h>

#define THREADS 8
#define WORDS 4096
#define ROUNDS 60

static unsigned long long shared_sum;      /* LOCK ADD from all threads; commutative */
static unsigned long long spin_hits;       /* count depends on timing, never printed */
static volatile int flag[THREADS];         /* set by the thread's own signal handler */
static atomic_int finished, release_all;
static __thread int me;
static atomic_int handled, handler_bad;

static uint64_t mix(uint64_t h, uint64_t v) { return (h ^ v) * 0x100000001b3ULL; }

static uint64_t compute(int t) {
    static uint32_t data[THREADS][WORDS] __attribute__((aligned(32)));
    static float real[THREADS][WORDS] __attribute__((aligned(32)));
    uint32_t *a = data[t];
    float *f = real[t];
    for (int i = 0; i < WORDS; i++) {
        a[i] = (uint32_t)(i * 2654435761u + t * 40503u + 1);
        f[i] = (float)((i % 97) + t) * 0.125f;
    }
    __m256i acc = _mm256_set1_epi32(t + 1);
    __m256 facc = _mm256_set1_ps(0.5f);
    const __m256i turn = _mm256_setr_epi32(3, 0, 5, 2, 7, 4, 1, 6);
    const __m256i bytes = _mm256_setr_epi8(1, 2, 3, 0, 5, 6, 7, 4, 9, 10, 11, 8, 13, 14, 15, 12,
                                           3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
    uint64_t h = 0xcbf29ce484222325ULL;
    for (int r = 0; r < ROUNDS; r++) {
        for (int i = 0; i < WORDS; i += 8) {
            __m256i x = _mm256_load_si256((const __m256i *)(a + i));
            acc = _mm256_add_epi32(acc, _mm256_mullo_epi32(x, _mm256_set1_epi32(r * 2 + 1)));
            acc = _mm256_xor_si256(acc, _mm256_srlv_epi32(x, _mm256_and_si256(acc, _mm256_set1_epi32(15))));
            acc = _mm256_shuffle_epi8(acc, bytes);
            acc = _mm256_permutevar8x32_epi32(acc, turn);
            _mm256_store_si256((__m256i *)(a + i), _mm256_add_epi32(x, acc));
            __m256 y = _mm256_load_ps(f + i);
            facc = _mm256_fmadd_ps(facc, _mm256_set1_ps(0.25f), y);
            _mm256_store_ps(f + i, _mm256_fmadd_ps(y, _mm256_set1_ps(0.5f), _mm256_set1_ps(1.0f)));
        }
        /* BMI and bit counts */
        uint64_t v = (uint64_t)a[r] * 0x9e3779b97f4a7c15ULL + t;
        h = mix(h, _pdep_u64(v, 0x5555555555555555ULL));
        h = mix(h, _pext_u64(v, 0x0f0f0f0f0f0f0f0fULL));
        h = mix(h, _bzhi_u64(v, r & 63));
        h = mix(h, __builtin_popcountll(v) + __builtin_ctzll(v | 1ULL << 63) * 100);
        h = mix(h, v << (r & 63) | v >> ((64 - r) & 63));
        h = mix(h, (uint64_t)((unsigned __int128)v * (v + 1) >> 64));
        /* gather and masked store: not translated */
        __m256i index = _mm256_setr_epi32(r, r + 9, r + 18, r + 27, r + 36, r + 45, r + 54, r + 63);
        __m256i got = _mm256_i32gather_epi32((const int *)a, index, 4);
        static int keep[THREADS][8];
        _mm256_maskstore_epi32(keep[t], _mm256_slli_epi32(got, 7), got);
        for (int k = 0; k < 8; k++) h = mix(h, (uint32_t)keep[t][k]);
        uint32_t out[8];
        _mm256_storeu_si256((__m256i *)out, acc);
        __atomic_fetch_add(&shared_sum, (unsigned long long)out[r & 7], __ATOMIC_SEQ_CST);
    }
    for (int i = 0; i < WORDS; i += 7) {
        uint32_t bits;
        memcpy(&bits, &f[i], 4);
        h = mix(h, ((uint64_t)a[i] << 32) | bits);
    }
    float last[8];
    _mm256_storeu_ps(last, facc);
    for (int k = 0; k < 8; k++) {
        uint32_t bits;
        memcpy(&bits, &last[k], 4);
        h = mix(h, bits);
    }
    return h;
}

/* Loads all YMM registers, works on two of them a fixed number of times, then spins until this
   thread's handler has run, yields and stores all of them. */
static void pinned(const uint32_t *in, uint32_t *out, volatile int *seen) {
    register unsigned long n __asm__("r8");
    __asm__ volatile(
        "vmovdqu 0(%[in]), %%ymm0\n\t"      "vmovdqu 32(%[in]), %%ymm1\n\t"
        "vmovdqu 64(%[in]), %%ymm2\n\t"     "vmovdqu 96(%[in]), %%ymm3\n\t"
        "vmovdqu 128(%[in]), %%ymm4\n\t"    "vmovdqu 160(%[in]), %%ymm5\n\t"
        "vmovdqu 192(%[in]), %%ymm6\n\t"    "vmovdqu 224(%[in]), %%ymm7\n\t"
        "vmovdqu 256(%[in]), %%ymm8\n\t"    "vmovdqu 288(%[in]), %%ymm9\n\t"
        "vmovdqu 320(%[in]), %%ymm10\n\t"   "vmovdqu 352(%[in]), %%ymm11\n\t"
        "vmovdqu 384(%[in]), %%ymm12\n\t"   "vmovdqu 416(%[in]), %%ymm13\n\t"
        "vmovdqu 448(%[in]), %%ymm14\n\t"   "vmovdqu 480(%[in]), %%ymm15\n\t"
        "xor %%r8d, %%r8d\n"
        "1:\n\t"
        "vpaddd %%ymm15, %%ymm14, %%ymm14\n\t"
        "vpxor %%ymm14, %%ymm13, %%ymm13\n\t"
        "vpermq $0x39, %%ymm12, %%ymm12\n\t"
        "inc %%r8\n\t"
        "test $1023, %%r8\n\t"
        "jnz 2f\n\t"
        "lock addq $1, %[hits]\n"
        "2:\n\t"
        "cmp $600000, %%r8\n\t"
        "jb 1b\n"
        "3:\n\t"
        "pause\n\t"
        "cmpl $0, (%[seen])\n\t"
        "je 3b\n\t"
        "mov $24, %%eax\n\t"
        "syscall\n\t"
        "vmovdqu %%ymm0, 0(%[out])\n\t"     "vmovdqu %%ymm1, 32(%[out])\n\t"
        "vmovdqu %%ymm2, 64(%[out])\n\t"    "vmovdqu %%ymm3, 96(%[out])\n\t"
        "vmovdqu %%ymm4, 128(%[out])\n\t"   "vmovdqu %%ymm5, 160(%[out])\n\t"
        "vmovdqu %%ymm6, 192(%[out])\n\t"   "vmovdqu %%ymm7, 224(%[out])\n\t"
        "vmovdqu %%ymm8, 256(%[out])\n\t"   "vmovdqu %%ymm9, 288(%[out])\n\t"
        "vmovdqu %%ymm10, 320(%[out])\n\t"  "vmovdqu %%ymm11, 352(%[out])\n\t"
        "vmovdqu %%ymm12, 384(%[out])\n\t"  "vmovdqu %%ymm13, 416(%[out])\n\t"
        "vmovdqu %%ymm14, 448(%[out])\n\t"  "vmovdqu %%ymm15, 480(%[out])\n\t"
        "vzeroupper"
        : [hits] "+m"(spin_hits), "=&r"(n)
        : [in] "r"(in), [out] "r"(out), [seen] "r"(seen)
        : "rax", "rcx", "r11", "cc", "memory", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6",
          "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15");
}

static void on_signal(int sig) {
    (void)sig;
    uint32_t junk[8], back[8];
    for (int k = 0; k < 8; k++) junk[k] = 0xdead0000u + me * 16 + k;
    __asm__ volatile(
        "vmovdqu (%[junk]), %%ymm0\n\t"
        "vmovdqa %%ymm0, %%ymm1\n\t"   "vmovdqa %%ymm0, %%ymm2\n\t"   "vmovdqa %%ymm0, %%ymm3\n\t"
        "vmovdqa %%ymm0, %%ymm4\n\t"   "vmovdqa %%ymm0, %%ymm5\n\t"   "vmovdqa %%ymm0, %%ymm6\n\t"
        "vmovdqa %%ymm0, %%ymm7\n\t"   "vmovdqa %%ymm0, %%ymm8\n\t"   "vmovdqa %%ymm0, %%ymm9\n\t"
        "vmovdqa %%ymm0, %%ymm10\n\t"  "vmovdqa %%ymm0, %%ymm11\n\t"  "vmovdqa %%ymm0, %%ymm12\n\t"
        "vmovdqa %%ymm0, %%ymm13\n\t"  "vmovdqa %%ymm0, %%ymm14\n\t"  "vmovdqa %%ymm0, %%ymm15\n\t"
        "vmovdqu %%ymm15, (%[back])"
        : : [junk] "r"(junk), [back] "r"(back)
        : "memory", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9",
          "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15");
    if (memcmp(junk, back, 32)) handler_bad = 1;
    handled++;
    flag[me] = 1;
}

/* What `pinned` must have stored: ymm14 += n*ymm15 and ymm13 ^= the running ymm14 each time round,
   ymm12 rotated n times (n = 600000, a multiple of 4), the rest unchanged. */
static int check(const uint32_t *in, const uint32_t *out) {
    uint32_t want[128];
    memcpy(want, in, sizeof want);
    for (int n = 0; n < 600000; n++)
        for (int k = 0; k < 8; k++) {
            want[14 * 8 + k] += want[15 * 8 + k];
            want[13 * 8 + k] ^= want[14 * 8 + k];
        }
    int bad = 0;
    for (int k = 0; k < 128; k++) bad += want[k] != out[k];
    return bad;
}

static uint64_t hashes[THREADS];
static int mismatches[THREADS];

static void *work(void *arg) {
    me = (int)(long)arg;
    hashes[me] = compute(me);
    uint32_t in[128], out[128];
    for (int k = 0; k < 128; k++) in[k] = (uint32_t)(me + 1) * 0x01000193u * (k + 7);
    memset(out, 0, sizeof out);
    pinned(in, out, &flag[me]);
    mismatches[me] = check(in, out);
    for (int k = 0; k < 128; k += 5) hashes[me] = mix(hashes[me], out[k]);
    finished++;
    while (!release_all) sched_yield();     /* stay alive while the others are still signalled */
    return NULL;
}

int main(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sa.sa_flags = SA_RESTART;
    CHECK(sigaction(SIGUSR1, &sa, NULL) == 0);
    pthread_t t[THREADS];
    for (long i = 0; i < THREADS; i++) OK(pthread_create(&t[i], NULL, work, (void *)i));
    while (finished < THREADS) {
        msleep(5);
        for (int i = 0; i < THREADS; i++) OK(pthread_kill(t[i], SIGUSR1));
    }
    release_all = 1;
    for (int i = 0; i < THREADS; i++) OK(pthread_join(t[i], NULL));
    for (int i = 0; i < THREADS; i++)
        printf("thread %d hash %016llx wrong registers %d\n", i, (unsigned long long)hashes[i], mismatches[i]);
    printf("shared %llu handler bad %d handled %s\n", shared_sum, (int)handler_bad,
           handled >= THREADS ? "yes" : "no");
    return 0;
}
