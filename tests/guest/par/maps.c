/* Mappings change while other threads are reading and writing next to them: mprotect splits a
   mapping (the runtime copies its pieces), mmap/munmap/madvise churn, and code made writable and
   executable again. A write or a translation that survives a change would show in a total. */
#include "../threads/common.h"
#include <sys/mman.h>

#define WRITERS 4
#define ROUNDS 300000
#define CHURNERS 2
#define CHURNS 400

static unsigned char *block;
static volatile int stop;

/* Writers count in their own page of one mapping, with a free page between each. */
static void *writer(void *arg) {
    long me = (long)arg;
    volatile uint64_t *slot = (uint64_t *)(block + me * 8192);
    for (int i = 0; i < ROUNDS; i++) slot[i % 16] += 1;
    return NULL;
}

/* Changes the protection of the pages between the writers' pages. */
static void *protector(void *arg) {
    while (!stop) {
        for (int k = 0; k < WRITERS; k++) {
            unsigned char *page = block + k * 8192 + 4096;
            CHECK(mprotect(page, 4096, PROT_READ) == 0);
            CHECK(mprotect(page, 4096, PROT_READ | PROT_WRITE) == 0);
            page[0]++;
        }
        sched_yield();
    }
    return arg;
}

static void *churn(void *arg) {
    long me = (long)arg;
    long bad = 0;
    for (int i = 0; i < CHURNS; i++) {
        size_t size = 4096 * (1 + i % 5);
        unsigned char *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        CHECK(p != MAP_FAILED);
        for (size_t k = 0; k < size; k += 64) p[k] = (unsigned char)(me + i);
        if (i % 3 == 0) {
            CHECK(madvise(p, 4096, MADV_DONTNEED) == 0);
            if (p[0] != 0) bad++;
        }
        for (size_t k = 4096; k < size; k += 64) bad += p[k] != (unsigned char)(me + i);
        CHECK(munmap(p, size) == 0);
    }
    return (void *)bad;
}

/* mov eax, imm32; ret, rewritten between calls. */
static long patch(void) {
    unsigned char *code = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(code != MAP_FAILED);
    long sum = 0;
    for (int i = 0; i < 100; i++) {
        CHECK(mprotect(code, 4096, PROT_READ | PROT_WRITE) == 0);
        code[0] = 0xB8;
        *(int *)(code + 1) = i;
        code[5] = 0xC3;
        CHECK(mprotect(code, 4096, PROT_READ | PROT_EXEC) == 0);
        int (*f)(void) = (int (*)(void))code;
        for (int k = 0; k < 100; k++) sum += f();
    }
    CHECK(munmap(code, 4096) == 0);
    return sum;
}

int main(void) {
    pthread_t w[WRITERS], c[CHURNERS], p;
    block = mmap(NULL, WRITERS * 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(block != MAP_FAILED);
    OK(pthread_create(&p, NULL, protector, NULL));
    for (long i = 0; i < WRITERS; i++) OK(pthread_create(&w[i], NULL, writer, (void *)i));
    for (long i = 0; i < CHURNERS; i++) OK(pthread_create(&c[i], NULL, churn, (void *)i));
    long code = patch();
    long bad = 0;
    for (int i = 0; i < CHURNERS; i++) {
        void *r;
        OK(pthread_join(c[i], &r));
        bad += (long)r;
    }
    for (int i = 0; i < WRITERS; i++) OK(pthread_join(w[i], NULL));
    stop = 1;
    OK(pthread_join(p, NULL));
    for (int k = 0; k < WRITERS; k++) {
        uint64_t total = 0;
        for (int i = 0; i < 16; i++) total += ((uint64_t *)(block + k * 8192))[i];
        printf("writer %d %llu\n", k, (unsigned long long)total);
    }
    printf("churn bad %ld patched %ld\n", bad, code);
    return 0;
}
