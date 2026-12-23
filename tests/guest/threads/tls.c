/* __thread storage, pthread keys with destructors, pthread_once, per-thread errno and floats. */
#include "common.h"

#define THREADS 8

static __thread long initialised = 1234;
static __thread char zeroed[4096];
static pthread_key_t key;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static atomic_int once_runs, destroyed;
static atomic_long destroyed_sum;
static pthread_barrier_t barrier;
static double results[THREADS];

static void destroy(void *value) {
    atomic_fetch_add(&destroyed, 1);
    atomic_fetch_add(&destroyed_sum, (intptr_t)value);
}

static void init(void) {
    msleep(20);                        /* others must wait for the initialiser */
    atomic_fetch_add(&once_runs, 1);
    OK(pthread_key_create(&key, destroy));
}

static void *run(void *arg) {
    intptr_t id = (intptr_t)arg;
    OK(pthread_once(&once, init));
    CHECK(atomic_load(&once_runs) == 1);
    CHECK(initialised == 1234 && zeroed[0] == 0 && zeroed[4095] == 0);
    CHECK(pthread_getspecific(key) == NULL);
    initialised = id;
    memset(zeroed, (int)id, sizeof zeroed);
    OK(pthread_setspecific(key, (void *)(id + 100)));
    errno = (int)id + 1;
    double x = 0;
    for (int i = 1; i <= 3000; i++) {
        x += 1.0 / (i + id);
        if (i % 1000 == 0) sched_yield();
    }
    int rc = pthread_barrier_wait(&barrier);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
    CHECK(initialised == id && zeroed[0] == id && zeroed[4095] == id);
    CHECK(pthread_getspecific(key) == (void *)(id + 100));
    results[id] = x;
    return NULL;
}

static void *see_errno(void *arg) {
    errno = 0;
    CHECK(close(-1) == -1 && errno == EBADF);
    return arg;
}

int main(void) {
    pthread_t t[THREADS];
    OK(pthread_barrier_init(&barrier, NULL, THREADS));
    for (int i = 0; i < THREADS; i++) OK(pthread_create(&t[i], NULL, run, (void *)(intptr_t)i));
    for (int i = 0; i < THREADS; i++) OK(pthread_join(t[i], NULL));
    CHECK(initialised == 1234 && zeroed[0] == 0);
    printf("once %d destructors %d sum %ld\n", atomic_load(&once_runs), atomic_load(&destroyed),
           atomic_load(&destroyed_sum));
    for (int i = 0; i < THREADS; i++) printf("float %d %.12f\n", i, results[i]);
    errno = E2BIG;
    OK(pthread_create(&t[0], NULL, see_errno, NULL));
    OK(pthread_join(t[0], NULL));
    CHECK(errno == E2BIG);
    printf("errno per thread\n");
    return 0;
}
