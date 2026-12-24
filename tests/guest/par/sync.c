/* Futex traffic: a contended mutex, a condition variable queue, a barrier, and many short lived
   threads (more than the host has processors to give them). */
#include "../threads/common.h"

#define THREADS 12
#define ROUNDS 2000

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t some = PTHREAD_COND_INITIALIZER, room = PTHREAD_COND_INITIALIZER;
static pthread_barrier_t barrier;
static long counter, queue[8], head, tail, sum, phase_bad;
static long phases[THREADS];

static void *count(void *arg) {
    long me = (long)arg;
    for (int i = 0; i < ROUNDS; i++) {
        OK(pthread_mutex_lock(&lock));
        counter++;
        OK(pthread_mutex_unlock(&lock));
    }
    for (int p = 0; p < 50; p++) {
        phases[me] = p;
        pthread_barrier_wait(&barrier);
        for (int t = 0; t < THREADS; t++)
            if (phases[t] < p) __atomic_fetch_add(&phase_bad, 1, __ATOMIC_SEQ_CST);
        pthread_barrier_wait(&barrier);
    }
    return NULL;
}

static void *produce(void *arg) {
    for (long i = 1; i <= ROUNDS; i++) {
        OK(pthread_mutex_lock(&lock));
        while (tail - head == 8) OK(pthread_cond_wait(&room, &lock));
        queue[tail++ % 8] = i;
        OK(pthread_cond_signal(&some));
        OK(pthread_mutex_unlock(&lock));
    }
    return arg;
}

static void *consume(void *arg) {
    for (long i = 0; i < ROUNDS; i++) {
        OK(pthread_mutex_lock(&lock));
        while (tail == head) OK(pthread_cond_wait(&some, &lock));
        sum += queue[head++ % 8];
        OK(pthread_cond_signal(&room));
        OK(pthread_mutex_unlock(&lock));
    }
    return arg;
}

static void *one(void *arg) {
    __atomic_fetch_add((long *)arg, 1, __ATOMIC_SEQ_CST);
    return NULL;
}

int main(void) {
    pthread_t t[THREADS];
    OK(pthread_barrier_init(&barrier, NULL, THREADS));
    for (long i = 0; i < THREADS; i++) OK(pthread_create(&t[i], NULL, count, (void *)i));
    for (int i = 0; i < THREADS; i++) OK(pthread_join(t[i], NULL));
    printf("counter %ld barrier bad %ld\n", counter, phase_bad);
    for (int i = 0; i < THREADS; i++) OK(pthread_create(&t[i], NULL, i % 2 ? consume : produce, NULL));
    for (int i = 0; i < THREADS; i++) OK(pthread_join(t[i], NULL));
    printf("queue sum %ld\n", sum);
    long born = 0;
    for (int round = 0; round < 40; round++) {
        for (int i = 0; i < THREADS; i++) OK(pthread_create(&t[i], NULL, one, &born));
        for (int i = 0; i < THREADS; i++) OK(pthread_join(t[i], NULL));
    }
    printf("short lived %ld\n", born);
    return 0;
}
