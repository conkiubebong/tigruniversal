/* Per-thread signals: pthread_kill targets, masks, EINTR and SA_RESTART on a blocked thread. */
#include "common.h"

static __thread volatile sig_atomic_t mine;
static atomic_int handled, stage;
static int fds[2];

static void handler(int sig) {
    mine = sig;
    atomic_fetch_add(&handled, 1);
}

static void install(int sig, int flags) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = handler;
    sa.sa_flags = flags;
    CHECK(sigaction(sig, &sa, NULL) == 0);
}

static void *interrupted(void *arg) {
    char c;
    CHECK(read(fds[0], &c, 1) == -1 && errno == EINTR);
    CHECK(mine == SIGUSR1);
    atomic_store(&stage, 1);
    return arg;
}

static void *restarted(void *arg) {
    char c = 0;
    CHECK(read(fds[0], &c, 1) == 1 && c == 'r');
    CHECK(mine == SIGWINCH);
    return arg;
}

static void *masked(void *arg) {
    sigset_t set, pending;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR2);
    OK(pthread_sigmask(SIG_BLOCK, &set, NULL));
    atomic_store(&stage, 2);
    while (atomic_load(&stage) != 3) msleep(1);
    CHECK(mine == 0);
    CHECK(sigpending(&pending) == 0 && sigismember(&pending, SIGUSR2));
    OK(pthread_sigmask(SIG_UNBLOCK, &set, NULL));
    CHECK(mine == SIGUSR2);
    return arg;
}

static void *receiver(void *arg) {
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGHUP);
    OK(pthread_sigmask(SIG_UNBLOCK, &set, NULL));
    atomic_store(&stage, 4);
    while (mine != SIGHUP) msleep(1);
    return arg;
}

int main(void) {
    pthread_t t;
    CHECK(pipe(fds) == 0);

    install(SIGUSR1, 0);
    OK(pthread_create(&t, NULL, interrupted, NULL));
    while (atomic_load(&stage) != 1) {   /* repeat: the first may arrive before the read */
        msleep(20);
        if (atomic_load(&stage) != 1) pthread_kill(t, SIGUSR1);
    }
    OK(pthread_join(t, NULL));
    CHECK(mine == 0 && atomic_load(&handled) >= 1);
    printf("EINTR in target thread only\n");

    install(SIGWINCH, SA_RESTART);
    atomic_store(&handled, 0);
    OK(pthread_create(&t, NULL, restarted, NULL));
    msleep(30);
    OK(pthread_kill(t, SIGWINCH));
    while (!atomic_load(&handled)) msleep(1);
    CHECK(write(fds[1], "r", 1) == 1);
    OK(pthread_join(t, NULL));
    printf("read restarted\n");

    install(SIGUSR2, 0);
    OK(pthread_create(&t, NULL, masked, NULL));
    while (atomic_load(&stage) != 2) msleep(1);
    OK(pthread_kill(t, SIGUSR2));
    msleep(10);
    atomic_store(&stage, 3);
    OK(pthread_join(t, NULL));
    CHECK(mine == 0);
    printf("blocked signal stayed pending on its thread\n");

    install(SIGHUP, 0);
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGHUP);
    OK(pthread_sigmask(SIG_BLOCK, &set, NULL));
    OK(pthread_create(&t, NULL, receiver, NULL));
    while (atomic_load(&stage) != 4) msleep(1);
    CHECK(kill(getpid(), SIGHUP) == 0);
    OK(pthread_join(t, NULL));
    CHECK(mine == 0);
    printf("process signal went to the unblocked thread\n");
    return 0;
}
