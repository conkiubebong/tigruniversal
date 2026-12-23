/* Reusable barrier: nobody enters a round early, one serial thread per round. */
#include "common.h"

#define THREADS 6
#define ROUNDS 100

static pthread_barrier_t barrier;
static atomic_int arrived[ROUNDS], serial;

static void *run(void *arg) {
    for (int r = 0; r < ROUNDS; r++) {
        atomic_fetch_add(&arrived[r], 1);
        int rc = pthread_barrier_wait(&barrier);
        CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
        if (rc == PTHREAD_BARRIER_SERIAL_THREAD) atomic_fetch_add(&serial, 1);
        CHECK(atomic_load(&arrived[r]) == THREADS);
    }
    return arg;
}

int main(void) {
    pthread_t t[THREADS];
    OK(pthread_barrier_init(&barrier, NULL, THREADS));
    for (int i = 0; i < THREADS; i++) OK(pthread_create(&t[i], NULL, run, NULL));
    for (int i = 0; i < THREADS; i++) OK(pthread_join(t[i], NULL));
    OK(pthread_barrier_destroy(&barrier));
    printf("rounds %d serial %d\n", ROUNDS, atomic_load(&serial));
    return 0;
}
