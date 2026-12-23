/* Detached threads, by attribute and by pthread_detach, including many short-lived ones. */
#include "common.h"

static sem_t done;
static atomic_long sum;

static void *run(void *arg) {
    atomic_fetch_add(&sum, (intptr_t)arg);
    CHECK(sem_post(&done) == 0);
    return NULL;
}

static void *self_detach(void *arg) {
    OK(pthread_detach(pthread_self()));
    return run(arg);
}

int main(void) {
    pthread_attr_t attr;
    pthread_t t;
    CHECK(sem_init(&done, 0, 0) == 0);
    OK(pthread_attr_init(&attr));
    OK(pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED));
    OK(pthread_attr_setstacksize(&attr, 65536));
    for (int batch = 0; batch < 10; batch++) {
        for (int i = 1; i <= 30; i++) {
            void *arg = (void *)(intptr_t)i;
            if (i % 3 == 0) OK(pthread_create(&t, &attr, run, arg));
            else if (i % 3 == 1) { OK(pthread_create(&t, NULL, run, arg)); OK(pthread_detach(t)); }
            else OK(pthread_create(&t, NULL, self_detach, arg));
        }
        for (int i = 0; i < 30; i++) CHECK(sem_wait(&done) == 0);
    }
    printf("detached 300 sum %ld\n", atomic_load(&sum));
    return 0;
}
