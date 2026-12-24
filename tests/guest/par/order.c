/* x86 memory ordering between threads: message passing (stores stay ordered, loads stay ordered)
   and Dekker's exclusion (MFENCE keeps a store before a later load). */
#include "../threads/common.h"

#define MESSAGES 200000
#define TURNS 3000

static volatile uint64_t data[16];
static volatile uint64_t flag;

static void *produce(void *arg) {
    for (uint64_t i = 1; i <= MESSAGES; i++) {
        data[i % 16] = i * 7;
        __asm__ __volatile__("" ::: "memory");
        flag = i;
        while (i - __atomic_load_n((const uint64_t *)arg, __ATOMIC_ACQUIRE) > 8) __asm__ __volatile__("pause");
    }
    return NULL;
}

static uint64_t taken;
static void *consume(void *arg) {
    uint64_t bad = 0;
    for (uint64_t next = 1; next <= MESSAGES; next++) {
        while (flag < next) __asm__ __volatile__("pause");
        __asm__ __volatile__("" ::: "memory");
        if (data[next % 16] != next * 7) bad++;
        __atomic_store_n(&taken, next, __ATOMIC_RELEASE);
    }
    *(uint64_t *)arg = bad;
    return NULL;
}

static volatile int want[2], turn;
static volatile long shared;

static void *dekker(void *arg) {
    int me = (int)(long)arg, other = 1 - me;
    for (int i = 0; i < TURNS; i++) {
        want[me] = 1;
        __asm__ __volatile__("mfence" ::: "memory");
        while (want[other]) {
            if (turn != me) {
                want[me] = 0;
                while (turn != me) __asm__ __volatile__("pause");
                want[me] = 1;
                __asm__ __volatile__("mfence" ::: "memory");
            }
        }
        __asm__ __volatile__("" ::: "memory");
        shared = shared + 1;
        __asm__ __volatile__("" ::: "memory");
        turn = other;
        want[me] = 0;
    }
    return NULL;
}

int main(void) {
    pthread_t a, b;
    uint64_t bad = 0;
    OK(pthread_create(&a, NULL, consume, &bad));
    OK(pthread_create(&b, NULL, produce, &taken));
    OK(pthread_join(a, NULL));
    OK(pthread_join(b, NULL));
    printf("messages %d bad %llu\n", MESSAGES, (unsigned long long)bad);
    OK(pthread_create(&a, NULL, dekker, (void *)0L));
    OK(pthread_create(&b, NULL, dekker, (void *)1L));
    OK(pthread_join(a, NULL));
    OK(pthread_join(b, NULL));
    printf("dekker %ld\n", shared);
    return 0;
}
