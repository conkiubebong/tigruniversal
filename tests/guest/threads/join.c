/* Create/join: return values, ids, many live threads, repeated creation, shared descriptors. */
#include "common.h"

#define MANY 64

static pid_t tids[MANY];
static pthread_barrier_t all;
static int shared_fd;

static void *identify(void *arg) {
    int i = (int)(intptr_t)arg;
    tids[i] = syscall(SYS_gettid);
    CHECK(getpid() != tids[i]);
    int rc = pthread_barrier_wait(&all);   /* all 64 alive at once */
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
    return (void *)(intptr_t)(i * i);
}

static void *early(void *arg) {
    pthread_exit((char *)arg + 1);
}

static void *self(void *arg) {
    *(pthread_t *)arg = pthread_self();
    return NULL;
}

static void *nested(void *arg) {
    intptr_t depth = (intptr_t)arg;
    if (!depth) return (void *)0;
    pthread_t t;
    void *r;
    OK(pthread_create(&t, NULL, nested, (void *)(depth - 1)));
    OK(pthread_join(t, &r));
    return (void *)((intptr_t)r + 1);
}

static void *writer(void *arg) {
    CHECK(write(shared_fd, "from worker", 11) == 11);
    CHECK(close(shared_fd) == 0);
    return arg;
}

int main(void) {
    pthread_t t[MANY];
    void *r;
    long sum = 0;
    CHECK(syscall(SYS_gettid) == getpid());
    OK(pthread_barrier_init(&all, NULL, MANY));
    for (int i = 0; i < MANY; i++) OK(pthread_create(&t[i], NULL, identify, (void *)(intptr_t)i));
    for (int i = MANY - 1; i >= 0; i--) { OK(pthread_join(t[i], &r)); sum += (intptr_t)r; }
    for (int i = 0; i < MANY; i++) for (int j = 0; j < i; j++) CHECK(tids[i] != tids[j]);
    printf("joined %d sum %ld\n", MANY, sum);

    for (int i = 0; i < 400; i++) {
        OK(pthread_create(&t[0], NULL, early, (void *)(intptr_t)i));
        OK(pthread_join(t[0], &r));
        CHECK((intptr_t)r == i + 1);
    }
    printf("sequential 400\n");

    pthread_t seen;
    OK(pthread_create(&t[0], NULL, self, &seen));
    OK(pthread_join(t[0], NULL));
    CHECK(pthread_equal(seen, t[0]) && !pthread_equal(seen, pthread_self()));
    printf("self ok\n");

    r = nested((void *)12);
    printf("nested %ld\n", (long)(intptr_t)r);

    int p[2];
    char buf[32] = { 0 };
    CHECK(pipe(p) == 0);
    shared_fd = p[1];
    OK(pthread_create(&t[0], NULL, writer, NULL));
    OK(pthread_join(t[0], NULL));
    CHECK(read(p[0], buf, sizeof buf - 1) == 11);
    CHECK(read(p[0], buf + 11, 1) == 0);
    printf("pipe: %s\n", buf);
    return 0;
}
