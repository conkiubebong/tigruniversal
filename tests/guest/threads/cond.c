/* Condition variables: bounded queue, broadcast, timed waits on both clocks. */
#include "common.h"

#define SLOTS 4
#define ITEMS 600
#define PRODUCERS 3
#define CONSUMERS 4

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t not_full = PTHREAD_COND_INITIALIZER, not_empty = PTHREAD_COND_INITIALIZER;
static int queue[SLOTS], head, used;

static void put(int v) {
    OK(pthread_mutex_lock(&lock));
    while (used == SLOTS) OK(pthread_cond_wait(&not_full, &lock));
    queue[(head + used++) % SLOTS] = v;
    OK(pthread_cond_signal(&not_empty));
    OK(pthread_mutex_unlock(&lock));
}

static int take(void) {
    OK(pthread_mutex_lock(&lock));
    while (used == 0) OK(pthread_cond_wait(&not_empty, &lock));
    int v = queue[head];
    head = (head + 1) % SLOTS;
    used--;
    OK(pthread_cond_signal(&not_full));
    OK(pthread_mutex_unlock(&lock));
    return v;
}

static void *produce(void *arg) {
    for (int i = 1; i <= ITEMS; i++) put(i);
    return arg;
}

static void *consume(void *arg) {
    long sum = 0, n = 0;
    for (int v; (v = take()) != -1; n++) sum += v;
    ((long *)arg)[0] = sum;
    ((long *)arg)[1] = n;
    return NULL;
}

static pthread_cond_t start = PTHREAD_COND_INITIALIZER, ready = PTHREAD_COND_INITIALIZER;
static int waiting, go, woken;

static void *waiter(void *arg) {
    OK(pthread_mutex_lock(&lock));
    waiting++;
    OK(pthread_cond_signal(&ready));
    while (!go) OK(pthread_cond_wait(&start, &lock));
    woken++;
    OK(pthread_mutex_unlock(&lock));
    return arg;
}

int main(void) {
    pthread_t p[PRODUCERS], c[CONSUMERS], w[16];
    long result[CONSUMERS][2], sum = 0, n = 0;
    for (int i = 0; i < CONSUMERS; i++) OK(pthread_create(&c[i], NULL, consume, result[i]));
    for (int i = 0; i < PRODUCERS; i++) OK(pthread_create(&p[i], NULL, produce, NULL));
    for (int i = 0; i < PRODUCERS; i++) OK(pthread_join(p[i], NULL));
    for (int i = 0; i < CONSUMERS; i++) put(-1);
    for (int i = 0; i < CONSUMERS; i++) { OK(pthread_join(c[i], NULL)); sum += result[i][0]; n += result[i][1]; }
    printf("queue items %ld sum %ld\n", n, sum);

    for (int i = 0; i < 16; i++) OK(pthread_create(&w[i], NULL, waiter, NULL));
    OK(pthread_mutex_lock(&lock));
    while (waiting < 16) OK(pthread_cond_wait(&ready, &lock));
    go = 1;
    OK(pthread_cond_broadcast(&start));
    OK(pthread_mutex_unlock(&lock));
    for (int i = 0; i < 16; i++) OK(pthread_join(w[i], NULL));
    printf("broadcast woke %d\n", woken);

    clockid_t clocks[2] = { CLOCK_REALTIME, CLOCK_MONOTONIC };
    for (int i = 0; i < 2; i++) {
        pthread_condattr_t attr;
        pthread_cond_t cond;
        OK(pthread_condattr_init(&attr));
        OK(pthread_condattr_setclock(&attr, clocks[i]));
        OK(pthread_cond_init(&cond, &attr));
        struct timespec begin, until = after_ms(clocks[i], 80);
        clock_gettime(CLOCK_MONOTONIC, &begin);
        OK(pthread_mutex_lock(&lock));
        int rc;
        while ((rc = pthread_cond_timedwait(&cond, &lock, &until)) == 0) { }
        CHECK(rc == ETIMEDOUT);
        CHECK(pthread_mutex_trylock(&lock) == EBUSY);   /* re-acquired */
        OK(pthread_mutex_unlock(&lock));
        CHECK(elapsed_ms(&begin) >= 60);
        printf("timedwait %d timed out\n", i);
    }
    return 0;
}
