/* fork from a threaded process: the child has one thread and a snapshot; the parent carries on. */
#include "common.h"

static atomic_long ticks;
static atomic_int stop;
static __thread int local = 1;
static int value = 10;

static void *ticker(void *arg) {
    while (!atomic_load(&stop)) { atomic_fetch_add(&ticks, 1); sched_yield(); }
    return arg;
}

static int run_child(int expect_local) {
    int p[2], status;
    char buf[64] = { 0 };
    CHECK(pipe(p) == 0);
    pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        close(p[0]);
        long before = atomic_load(&ticks);
        msleep(30);
        int frozen = atomic_load(&ticks) == before;   /* the other threads do not exist here */
        int one = syscall(SYS_gettid) == getpid();
        value++;
        char out[64];
        int n = snprintf(out, sizeof out, "value %d local %d frozen %d leader %d", value, local, frozen, one);
        CHECK(local == expect_local && write(p[1], out, n) == n);
        _exit(3);
    }
    close(p[1]);
    size_t got = 0;
    ssize_t n;
    while ((n = read(p[0], buf + got, sizeof buf - 1 - got)) > 0) got += n;
    close(p[0]);
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status));
    printf("child: %s, status %d, parent value %d\n", buf, WEXITSTATUS(status), value);
    return 0;
}

static void *fork_in_worker(void *arg) {
    local = 2;
    run_child(2);
    return arg;
}

int main(void) {
    pthread_t t[3], f;
    for (int i = 0; i < 3; i++) OK(pthread_create(&t[i], NULL, ticker, NULL));
    while (atomic_load(&ticks) < 10) sched_yield();
    run_child(1);
    OK(pthread_create(&f, NULL, fork_in_worker, NULL));
    OK(pthread_join(f, NULL));
    long before = atomic_load(&ticks);
    while (atomic_load(&ticks) < before + 10) sched_yield();   /* parent threads still run */
    atomic_store(&stop, 1);
    for (int i = 0; i < 3; i++) OK(pthread_join(t[i], NULL));
    printf("parent done\n");
    return 0;
}
