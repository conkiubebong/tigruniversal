/* fork while other threads run, signals to threads that never make a system call, and threads in
   a forked child. */
#include "../threads/common.h"

#define BUSY 6
#define FORKS 30
#define KICKS 200

static volatile int stop;
static uint64_t counters[BUSY][8];

/* Keeps a == b except between the two increments. */
static void *busy(void *arg) {
    volatile uint64_t *c = counters[(long)arg];
    while (!stop) {
        c[0]++;
        c[1]++;
    }
    return NULL;
}

static volatile sig_atomic_t kicks;
static _Thread_local int my_kicks;
static void on_kick(int sig) {
    (void)sig;
    kicks++;
    my_kicks++;
}

static void *kicked(void *arg) {
    while (my_kicks < KICKS) __asm__ __volatile__("pause");
    *(int *)arg = my_kicks;
    return NULL;
}

static void *child_work(void *arg) {
    for (int i = 0; i < 100000; i++) __atomic_fetch_add((long *)arg, 1, __ATOMIC_SEQ_CST);
    return NULL;
}

int main(void) {
    pthread_t b[BUSY], k;
    for (long i = 0; i < BUSY; i++) OK(pthread_create(&b[i], NULL, busy, (void *)i));

    int torn = 0, ok = 0;
    for (int i = 0; i < FORKS; i++) {
        pid_t pid = fork();
        CHECK(pid >= 0);
        if (pid == 0) {
            /* The snapshot: each pair differs by at most the one increment in flight, and does
               not move, since only the forking thread is here. */
            int bad = 0;
            uint64_t first[BUSY];
            for (int t = 0; t < BUSY; t++) {
                uint64_t a = counters[t][0], c = counters[t][1];
                if (a != c && a != c + 1) bad = 1;
                first[t] = a;
            }
            for (volatile int spin = 0; spin < 2000; spin++) { }
            for (int t = 0; t < BUSY; t++) bad |= first[t] != counters[t][0];
            if (i % 10 == 0) {
                long total = 0;
                pthread_t c1, c2;
                OK(pthread_create(&c1, NULL, child_work, &total));
                OK(pthread_create(&c2, NULL, child_work, &total));
                OK(pthread_join(c1, NULL));
                OK(pthread_join(c2, NULL));
                bad |= total != 200000;
            }
            _exit(bad);
        }
        int status;
        CHECK(waitpid(pid, &status, 0) == pid);
        CHECK(WIFEXITED(status));
        if (WEXITSTATUS(status)) torn++; else ok++;
    }
    printf("forks %d torn %d\n", ok, torn);

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_kick;
    OK(sigaction(SIGUSR1, &sa, NULL));
    int got = 0;
    OK(pthread_create(&k, NULL, kicked, &got));
    for (int i = 0; i < KICKS; i++) {
        OK(pthread_kill(k, SIGUSR1));
        while (kicks <= i) sched_yield();
    }
    OK(pthread_join(k, NULL));
    printf("kicks %d in thread %d\n", (int)kicks, got);

    stop = 1;
    for (int i = 0; i < BUSY; i++) OK(pthread_join(b[i], NULL));
    int equal = 0;
    for (int i = 0; i < BUSY; i++) equal += counters[i][0] == counters[i][1];
    printf("busy ended %d\n", equal);
    return 0;
}
