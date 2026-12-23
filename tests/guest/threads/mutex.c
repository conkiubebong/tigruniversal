/* Mutex contention and types, and preemption of threads that never make a system call. */
#include "common.h"

#define THREADS 8
#define ROUNDS 3000

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static long counter;

static void *count(void *arg) {
    for (int i = 0; i < ROUNDS; i++) {
        OK(pthread_mutex_lock(&lock));
        long seen = counter;
        if (i % 500 == 0) sched_yield();   /* switch while holding the lock */
        counter = seen + 1;
        OK(pthread_mutex_unlock(&lock));
    }
    return arg;
}

static void *try_held(void *arg) {
    pthread_mutex_t *m = arg;
    CHECK(pthread_mutex_trylock(m) == EBUSY);
    struct timespec until = after_ms(CLOCK_REALTIME, 30);
    CHECK(pthread_mutex_timedlock(m, &until) == ETIMEDOUT);
    return NULL;
}

static void *unlock_foreign(void *arg) {
    CHECK(pthread_mutex_unlock(arg) == EPERM);
    return NULL;
}

static atomic_int turn;
static void *spinner(void *arg) {
    int me = (int)(intptr_t)arg;
    for (int i = 0; i < 20; i++) {
        while (atomic_load(&turn) % 2 != me) { }
        atomic_fetch_add(&turn, 1);
    }
    return NULL;
}

static atomic_long atom;
static void *add(void *arg) {
    for (int i = 0; i < 20000; i++) atomic_fetch_add(&atom, 1);
    return arg;
}

int main(void) {
    pthread_t t[THREADS];
    for (int i = 0; i < THREADS; i++) OK(pthread_create(&t[i], NULL, count, NULL));
    for (int i = 0; i < THREADS; i++) OK(pthread_join(t[i], NULL));
    printf("counter %ld\n", counter);

    for (int i = 0; i < 4; i++) OK(pthread_create(&t[i], NULL, add, NULL));
    for (int i = 0; i < 4; i++) OK(pthread_join(t[i], NULL));
    printf("atomic %ld\n", atomic_load(&atom));

    pthread_mutexattr_t attr;
    pthread_mutex_t recursive, checked;
    OK(pthread_mutexattr_init(&attr));
    OK(pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE));
    OK(pthread_mutex_init(&recursive, &attr));
    for (int i = 0; i < 3; i++) OK(pthread_mutex_lock(&recursive));
    for (int i = 0; i < 2; i++) OK(pthread_mutex_unlock(&recursive));
    OK(pthread_create(&t[0], NULL, try_held, &recursive));
    OK(pthread_join(t[0], NULL));
    OK(pthread_mutex_unlock(&recursive));
    printf("recursive ok\n");

    OK(pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK));
    OK(pthread_mutex_init(&checked, &attr));
    OK(pthread_mutex_lock(&checked));
    CHECK(pthread_mutex_lock(&checked) == EDEADLK);
    OK(pthread_create(&t[0], NULL, unlock_foreign, &checked));
    OK(pthread_join(t[0], NULL));
    OK(pthread_mutex_unlock(&checked));
    printf("errorcheck ok\n");

    for (int i = 0; i < 2; i++) OK(pthread_create(&t[i], NULL, spinner, (void *)(intptr_t)i));
    for (int i = 0; i < 2; i++) OK(pthread_join(t[i], NULL));
    printf("spin turns %d\n", atomic_load(&turn));
    return 0;
}
