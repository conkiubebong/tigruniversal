/* Signals the process sends itself, masks, and handlers for CPU faults. */
#define _GNU_SOURCE
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t hits;
static sigjmp_buf back;

static void count(int sig) { hits = hits * 100 + sig; }

static void info(int sig, siginfo_t *si, void *context) {
    sigset_t now;
    sigprocmask(SIG_BLOCK, 0, &now);
    printf("info %d %d self %d blocked %d %d context %d\n", sig, si->si_signo, si->si_pid == getpid(),
           sigismember(&now, sig), sigismember(&now, SIGUSR2), context != 0);
}

static void fault(int sig, siginfo_t *si, void *context) {
    (void)context;
    printf("fault %d addr %d code %d\n", sig, (int)(long)si->si_addr == 16, si->si_code);
    siglongjmp(back, sig);
}

static void fpe(int sig) { siglongjmp(back, sig); }

int main(void) {
    signal(SIGINT, count);
    signal(SIGTERM, count);
    raise(SIGINT);
    raise(SIGTERM);
    printf("hits %d\n", (int)hits);

    sigset_t set, pending_old;
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGTERM);
    hits = 0;
    sigprocmask(SIG_BLOCK, &set, &pending_old);
    raise(SIGTERM);
    raise(SIGINT);
    raise(SIGINT);
    printf("blocked %d\n", (int)hits);
    sigprocmask(SIG_SETMASK, &pending_old, 0);
    printf("delivered %d\n", hits == 215 || hits == 1502);

    struct sigaction sa, old;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = info;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaddset(&sa.sa_mask, SIGUSR2);
    sigaction(SIGUSR1, &sa, 0);
    raise(SIGUSR1);
    sigaction(SIGUSR1, 0, &old);
    printf("old %d %d\n", old.sa_sigaction == info, (old.sa_flags & SA_SIGINFO) != 0);

    /* The FP state of the interrupted code survives a handler. */
    volatile double x = 1.25;
    double y = x * 3;
    signal(SIGUSR2, count);
    raise(SIGUSR2);
    printf("fp %.2f\n", y + x);

    signal(SIGHUP, SIG_IGN);
    signal(SIGCHLD, SIG_DFL);
    raise(SIGHUP);
    raise(SIGCHLD);
    printf("ignored ok\n");

    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = fault;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, 0);
    for (int i = 0; i < 3; i++)
        if (sigsetjmp(back, 1) == 0)
            *(volatile int *)16 = i;
    signal(SIGFPE, fpe);
    volatile int zero = 0;
    int got = sigsetjmp(back, 1);
    if (got == 0)
        printf("%d\n", 100 / zero);
    printf("fpe %d\n", got);
    printf("kill 0 %d kill none %d\n", kill(getpid(), 0), sigaction(SIGKILL, &sa, 0));
    return 0;
}
