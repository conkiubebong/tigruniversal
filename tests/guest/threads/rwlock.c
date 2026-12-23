/* Read/write lock: readers share, writers exclude, try and timed variants. */
#include "common.h"

#define READERS 5
#define WRITERS 3

static pthread_rwlock_t lock = PTHREAD_RWLOCK_INITIALIZER;
static pthread_barrier_t inside;
static long a, b;
static atomic_int writing;

static void *share(void *arg) {
    OK(pthread_rwlock_rdlock(&lock));
    int rc = pthread_barrier_wait(&inside);   /* returns only if all hold the read lock at once */
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
    OK(pthread_rwlock_unlock(&lock));
    return arg;
}

static void *reader(void *arg) {
    for (int i = 0; i < 300; i++) {
        OK(pthread_rwlock_rdlock(&lock));
        CHECK(a == b && !atomic_load(&writing));
        sched_yield();
        CHECK(a == b);
        OK(pthread_rwlock_unlock(&lock));
    }
    return arg;
}

static void *writer(void *arg) {
    for (int i = 0; i < 100; i++) {
        OK(pthread_rwlock_wrlock(&lock));
        CHECK(atomic_exchange(&writing, 1) == 0);
        a++;
        sched_yield();
        b++;
        atomic_store(&writing, 0);
        OK(pthread_rwlock_unlock(&lock));
        sched_yield();
    }
    return arg;
}

static void *blocked_writer(void *arg) {
    CHECK(pthread_rwlock_trywrlock(&lock) == EBUSY);
    struct timespec until = after_ms(CLOCK_REALTIME, 30);
    CHECK(pthread_rwlock_timedwrlock(&lock, &until) == ETIMEDOUT);
    return arg;
}

int main(void) {
    pthread_t t[READERS + WRITERS];
    OK(pthread_barrier_init(&inside, NULL, READERS));
    for (int i = 0; i < READERS; i++) OK(pthread_create(&t[i], NULL, share, NULL));
    for (int i = 0; i < READERS; i++) OK(pthread_join(t[i], NULL));
    printf("shared readers %d\n", READERS);

    OK(pthread_rwlock_rdlock(&lock));
    OK(pthread_create(&t[0], NULL, blocked_writer, NULL));
    OK(pthread_join(t[0], NULL));
    OK(pthread_rwlock_unlock(&lock));
    printf("writer excluded\n");

    for (int i = 0; i < READERS + WRITERS; i++)
        OK(pthread_create(&t[i], NULL, i < READERS ? reader : writer, NULL));
    for (int i = 0; i < READERS + WRITERS; i++) OK(pthread_join(t[i], NULL));
    printf("writes %ld %ld\n", a, b);
    return 0;
}
