/* Semaphores: strict ping-pong, counting, try and timed waits. */
#include "common.h"

static sem_t ping, pong, pool;
static atomic_int inside, peak;
static int ball;

static void *partner(void *arg) {
    for (int i = 0; i < 500; i++) {
        CHECK(sem_wait(&ping) == 0);
        CHECK(ball % 2 == 0);
        ball++;
        CHECK(sem_post(&pong) == 0);
    }
    return arg;
}

static void *limited(void *arg) {
    for (int i = 0; i < 50; i++) {
        CHECK(sem_wait(&pool) == 0);
        int now = atomic_fetch_add(&inside, 1) + 1, old = atomic_load(&peak);
        while (now > old && !atomic_compare_exchange_weak(&peak, &old, now)) { }
        sched_yield();
        atomic_fetch_sub(&inside, 1);
        CHECK(sem_post(&pool) == 0);
    }
    return arg;
}

int main(void) {
    pthread_t t[8];
    int value;
    CHECK(sem_init(&ping, 0, 0) == 0 && sem_init(&pong, 0, 0) == 0 && sem_init(&pool, 0, 3) == 0);
    OK(pthread_create(&t[0], NULL, partner, NULL));
    for (int i = 0; i < 500; i++) {
        ball++;
        ball++;
        ball -= 2;
        CHECK(sem_post(&ping) == 0);
        CHECK(sem_wait(&pong) == 0);
        CHECK(ball % 2 == 1);
        ball++;
    }
    OK(pthread_join(t[0], NULL));
    printf("ball %d\n", ball);

    for (int i = 0; i < 8; i++) OK(pthread_create(&t[i], NULL, limited, NULL));
    for (int i = 0; i < 8; i++) OK(pthread_join(t[i], NULL));
    CHECK(sem_getvalue(&pool, &value) == 0);
    CHECK(atomic_load(&peak) >= 1 && atomic_load(&peak) <= 3);
    printf("pool value %d\n", value);

    CHECK(sem_trywait(&ping) == -1 && errno == EAGAIN);
    struct timespec begin, until = after_ms(CLOCK_REALTIME, 80);
    clock_gettime(CLOCK_MONOTONIC, &begin);
    CHECK(sem_timedwait(&ping, &until) == -1 && errno == ETIMEDOUT);
    CHECK(elapsed_ms(&begin) >= 60);
    printf("trywait and timedwait ok\n");
    return 0;
}
