/* pthread behaviour compared with native Linux (run_threads.ps1). Output is deterministic.
   Argument: a mode, default "all". */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static long counter;
static __thread long mine = 7;
static __thread char scratch[64];

static void *adder(void *arg) {
    long id = (long)arg;
    mine += id;
    snprintf(scratch, sizeof scratch, "thread %ld", id);
    for (int i = 0; i < 2000; i++) {
        pthread_mutex_lock(&lock);
        counter++;
        if (i % 500 == 0)
            sched_yield();
        pthread_mutex_unlock(&lock);
    }
    if (atoi(scratch + 7) != id || mine != 7 + id)
        return (void *)-1L;
    return (void *)(id * id);
}

static void test_mutex_join_tls(void) {
    pthread_t t[8];
    long sum = 0;
    for (long i = 0; i < 8; i++)
        if (pthread_create(&t[i], NULL, adder, (void *)i))
            exit(2);
    for (int i = 0; i < 8; i++) {
        void *r;
        pthread_join(t[i], &r);
        sum += (long)r;
    }
    printf("mutex counter %ld sum %ld main tls %ld\n", counter, sum, mine);
}

/* bounded queue with two condition variables */
static int queue[4], used, head, finished;
static pthread_cond_t space = PTHREAD_COND_INITIALIZER;

static void *consumer(void *arg) {
    long total = 0;
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&lock);
        while (!used && !finished)
            pthread_cond_wait(&cond, &lock);
        if (!used && finished) {
            pthread_mutex_unlock(&lock);
            return (void *)total;
        }
        total += queue[head];
        head = (head + 1) % 4;
        used--;
        pthread_cond_signal(&space);
        pthread_mutex_unlock(&lock);
    }
}

static void test_condvar(void) {
    pthread_t t[3];
    long total = 0;
    for (int i = 0; i < 3; i++)
        pthread_create(&t[i], NULL, consumer, NULL);
    for (int i = 1; i <= 3000; i++) {
        pthread_mutex_lock(&lock);
        while (used == 4)
            pthread_cond_wait(&space, &lock);
        queue[(head + used) % 4] = i;
        used++;
        pthread_cond_signal(&cond);
        pthread_mutex_unlock(&lock);
    }
    pthread_mutex_lock(&lock);
    finished = 1;
    pthread_cond_broadcast(&cond);
    pthread_mutex_unlock(&lock);
    for (int i = 0; i < 3; i++) {
        void *r;
        pthread_join(t[i], &r);
        total += (long)r;
    }
    printf("condvar total %ld\n", total);
}

static pthread_barrier_t barrier;
static atomic_int phase[5], serial;

static void *stepper(void *arg) {
    long bad = 0;
    (void)arg;
    for (int p = 0; p < 5; p++) {
        atomic_fetch_add(&phase[p], 1);
        if (pthread_barrier_wait(&barrier) == PTHREAD_BARRIER_SERIAL_THREAD)
            atomic_fetch_add(&serial, 1);
        if (atomic_load(&phase[p]) != 6)
            bad++;
    }
    return (void *)bad;
}

static void test_barrier(void) {
    pthread_t t[6];
    long bad = 0;
    pthread_barrier_init(&barrier, NULL, 6);
    for (int i = 0; i < 6; i++)
        pthread_create(&t[i], NULL, stepper, NULL);
    for (int i = 0; i < 6; i++) {
        void *r;
        pthread_join(t[i], &r);
        bad += (long)r;
    }
    pthread_barrier_destroy(&barrier);
    printf("barrier bad %ld serial %d\n", bad, atomic_load(&serial));
}

static sem_t done;
static void *detached(void *arg) {
    char *p = malloc(100000);
    memset(p, 1, 100000);
    atomic_fetch_add((atomic_int *)arg, p[99999]);
    free(p);
    sem_post(&done);
    return NULL;
}

static void test_detached_many(void) {
    atomic_int count = 0;
    pthread_attr_t a;
    sem_init(&done, 0, 0);
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&a, 128 * 1024);
    for (int i = 0; i < 200; i++) {
        pthread_t t;
        int e = pthread_create(&t, i % 2 ? &a : NULL, detached, &count);
        if (e) {
            printf("create %d failed %d\n", i, e);
            exit(2);
        }
        if (i % 2 == 0)
            pthread_detach(t);
        if (i % 10 == 9)
            for (int k = 0; k < 10; k++)
                sem_wait(&done);
    }
    printf("detached %d\n", atomic_load(&count));
}

static void *sleeper(void *arg) {
    pthread_mutex_lock((pthread_mutex_t *)arg);
    pthread_mutex_unlock((pthread_mutex_t *)arg);
    return NULL;
}

static void test_many_alive(void) {
    enum { N = 40 };
    pthread_t t[N];
    pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
    int n = 0;
    pthread_mutex_lock(&gate);
    for (int i = 0; i < N; i++)
        n += pthread_create(&t[i], NULL, sleeper, &gate) == 0;
    pthread_mutex_unlock(&gate);
    for (int i = 0; i < n; i++)
        pthread_join(t[i], NULL);
    printf("alive %d\n", n);
}

/* preemption: a spinning thread must not keep the others from running */
static atomic_int flag, ticks;
static void *spinner(void *arg) {
    (void)arg;
    while (!atomic_load(&flag))
        atomic_fetch_add(&ticks, 1);
    return NULL;
}

static void test_spin(void) {
    pthread_t t;
    pthread_spinlock_t s;
    pthread_create(&t, NULL, spinner, NULL);
    while (!atomic_load(&ticks))
        ;
    atomic_store(&flag, 1);
    pthread_join(t, NULL);
    pthread_spin_init(&s, 0);
    pthread_spin_lock(&s);
    int busy = pthread_spin_trylock(&s);
    pthread_spin_unlock(&s);
    printf("spin ok %d\n", busy == EBUSY);
}

static pthread_once_t once = PTHREAD_ONCE_INIT;
static int inits;
static pthread_key_t key;
static atomic_int destroyed;
static void init(void) { inits++; }
static void destroy(void *p) { atomic_fetch_add(&destroyed, (int)(long)p); }
static pthread_rwlock_t rw = PTHREAD_RWLOCK_INITIALIZER;

static void *keyed(void *arg) {
    pthread_once(&once, init);
    pthread_setspecific(key, arg);
    pthread_rwlock_rdlock(&rw);
    sched_yield();
    pthread_rwlock_unlock(&rw);
    pthread_rwlock_wrlock(&rw);
    counter++;
    pthread_rwlock_unlock(&rw);
    return pthread_getspecific(key);
}

static void test_once_key_rwlock(void) {
    pthread_t t[5];
    long sum = 0;
    counter = 0;
    pthread_key_create(&key, destroy);
    for (long i = 1; i <= 5; i++)
        pthread_create(&t[i - 1], NULL, keyed, (void *)i);
    for (int i = 0; i < 5; i++) {
        void *r;
        pthread_join(t[i], &r);
        sum += (long)r;
    }
    printf("once %d key %ld destroyed %d rw %ld\n", inits, sum, atomic_load(&destroyed), counter);
}

static void test_timed(void) {
    struct timespec a, b, ts;
    pthread_mutex_lock(&lock);
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += 50000000;
    if (ts.tv_nsec >= 1000000000) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000;
    }
    clock_gettime(CLOCK_MONOTONIC, &a);
    int e = pthread_cond_timedwait(&cond, &lock, &ts);
    clock_gettime(CLOCK_MONOTONIC, &b);
    pthread_mutex_unlock(&lock);
    long ms = (b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000;
    printf("timedwait %d waited %d\n", e == ETIMEDOUT, ms >= 45);
}

static void *timed_other(void *arg) {
    (void)arg;
    test_timed();
    usleep(20000);
    return NULL;
}

static atomic_int got_signal;
static __thread int my_flag;
static void on_usr1(int s) {
    (void)s;
    my_flag = 1;
    atomic_fetch_add(&got_signal, 1);
}

static atomic_int ready;
static void *signalled(void *arg) {
    sigset_t set;
    (void)arg;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR2);
    pthread_sigmask(SIG_BLOCK, &set, NULL);
    atomic_store(&ready, 1);
    while (!my_flag)
        usleep(1000);
    pthread_sigmask(SIG_BLOCK, NULL, &set);
    return (void *)(long)(sigismember(&set, SIGUSR2) + 10 * my_flag);
}

static void *waiting(void *arg) {
    pthread_mutex_lock(&lock);
    pthread_cleanup_push((void (*)(void *))pthread_mutex_unlock, &lock);
    for (;;)
        pthread_cond_wait(&cond, &lock);
    pthread_cleanup_pop(1);
    return arg;
}

static void *reading(void *arg) {
    char c;
    if (read(*(int *)arg, &c, 1) == 1)
        return (void *)(long)c;
    return NULL;
}

static void test_signals_cancel_pipe(void) {
    pthread_t t;
    void *r;
    sigset_t set;
    signal(SIGUSR1, on_usr1);
    pthread_create(&t, NULL, signalled, NULL);
    while (!atomic_load(&ready))
        sched_yield();
    pthread_kill(t, SIGUSR1);
    pthread_join(t, &r);
    pthread_sigmask(SIG_BLOCK, NULL, &set);
    printf("thread signal %ld main mask %d flag %d count %d\n", (long)r, sigismember(&set, SIGUSR2), my_flag,
           atomic_load(&got_signal));
    pthread_create(&t, NULL, waiting, NULL);
    usleep(10000);
    pthread_cancel(t);
    pthread_join(t, &r);
    int free_again = pthread_mutex_trylock(&lock) == 0;
    pthread_mutex_unlock(&lock);
    printf("cancel %d unlocked %d\n", r == PTHREAD_CANCELED, free_again);
    int fd[2];
    if (pipe(fd))
        exit(2);
    pthread_create(&t, NULL, reading, &fd[0]);
    usleep(5000);
    if (write(fd[1], "x", 1) != 1)
        exit(2);
    pthread_join(t, &r);
    printf("pipe across threads %ld\n", (long)r);
}

/* <linux/futex.h> is not in the musl tree. */
#define FUTEX_CMP_REQUEUE_PRIVATE (4 | 128)
#define FUTEX_WAKE_PRIVATE (1 | 128)
#define FUTEX_WAIT_PRIVATE (0 | 128)
#define FUTEX_WAIT_BITSET_PRIVATE (9 | 128)
#define FUTEX_WAKE_BITSET_PRIVATE (10 | 128)
static int word_a, word_b;
static atomic_int parked, woken;
static void *parking(void *arg) {
    int bits = (int)(long)arg;
    atomic_fetch_add(&parked, 1);
    syscall(SYS_futex, &word_a, FUTEX_WAIT_BITSET_PRIVATE, 0, NULL, NULL, bits);
    atomic_fetch_add(&woken, 1);
    return NULL;
}

static void settle(int n) {
    while (atomic_load(&parked) < n)
        sched_yield();
    usleep(20000);
}

static void test_futex(void) {
    pthread_t t[5];
    for (long i = 0; i < 5; i++)
        pthread_create(&t[i], NULL, parking, (void *)(i < 2 ? 1L : 2L));
    settle(5);
    long one = syscall(SYS_futex, &word_a, FUTEX_WAKE_BITSET_PRIVATE, 100, NULL, NULL, 1);
    long mismatch = syscall(SYS_futex, &word_a, FUTEX_CMP_REQUEUE_PRIVATE, 1, 100L, &word_b, 7);
    int error = errno;
    long moved = syscall(SYS_futex, &word_a, FUTEX_CMP_REQUEUE_PRIVATE, 1, 100L, &word_b, 0);
    long left = syscall(SYS_futex, &word_a, FUTEX_WAKE_PRIVATE, 100);
    long rest = syscall(SYS_futex, &word_b, FUTEX_WAKE_PRIVATE, 100);
    for (int i = 0; i < 5; i++)
        pthread_join(t[i], NULL);
    struct timespec ts = {0, 1000000};
    long timed = syscall(SYS_futex, &word_a, FUTEX_WAIT_PRIVATE, 0, &ts, NULL, 0);
    printf("futex bitset %ld requeue %ld %d %ld left %ld rest %ld woken %d timeout %d\n", one, mismatch,
           error == EAGAIN, moved, left, rest, atomic_load(&woken), timed == -1 && errno == ETIMEDOUT);
}

/* a process signal goes to a thread that does not block it */
static void *taker(void *arg) {
    sigset_t none;
    (void)arg;
    sigemptyset(&none);
    pthread_sigmask(SIG_SETMASK, &none, NULL);
    atomic_store(&ready, 2);
    while (!my_flag)
        usleep(1000);
    return NULL;
}

static void test_process_signal(void) {
    pthread_t t;
    sigset_t set, old;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    pthread_sigmask(SIG_BLOCK, &set, &old);
    pthread_create(&t, NULL, taker, NULL);
    while (atomic_load(&ready) != 2)
        sched_yield();
    int before = atomic_load(&got_signal);
    kill(getpid(), SIGUSR1);
    pthread_join(t, NULL);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    printf("process signal %d main flag %d\n", atomic_load(&got_signal) - before, my_flag);
}

static void *die_holding(void *arg) {
    pthread_mutex_lock((pthread_mutex_t *)arg);
    return NULL;
}

static void test_robust(void) {
    pthread_mutex_t m;
    pthread_mutexattr_t a;
    pthread_t t;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_setrobust(&a, PTHREAD_MUTEX_ROBUST);
    pthread_mutex_init(&m, &a);
    pthread_create(&t, NULL, die_holding, &m);
    pthread_join(t, NULL);
    int e = pthread_mutex_lock(&m);
    printf("robust owner dead %d\n", e == EOWNERDEAD);
    pthread_mutex_consistent(&m);
    pthread_mutex_unlock(&m);
}

static atomic_long background;
static void *busy(void *arg) {
    (void)arg;
    for (;;) {
        atomic_fetch_add(&background, 1);
        sched_yield();
    }
}

static void *forker(void *arg) {
    (void)arg;
    int status;
    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid == 0) {
        long before = atomic_load(&background);
        for (int i = 0; i < 100; i++)
            sched_yield();
        usleep(5000);
        _exit(before == atomic_load(&background) && syscall(SYS_gettid) == getpid() && getppid() == parent ? 3 : 4);
    }
    waitpid(pid, &status, 0);
    return (void *)(long)WEXITSTATUS(status);
}

static void test_fork(void) {
    pthread_t a, b;
    void *r;
    pthread_create(&a, NULL, busy, NULL);
    pthread_create(&b, NULL, forker, NULL);
    pthread_join(b, &r);
    printf("fork child %ld, main tid is pid %d\n", (long)r, syscall(SYS_gettid) == getpid());
    int status = system("exit 0") == -1;
    (void)status;
}

static void *exiting(void *arg) {
    usleep(1000);
    printf("exit from a thread\n");
    exit((int)(long)arg);
}

static void *execing(void *arg) {
    char **argv = arg;
    usleep(1000);
    execl("/proc/self/exe", argv[0], "after-exec", (char *)NULL);
    _exit(9);
}

static void *last(void *arg) {
    usleep(5000);
    printf("last thread ends after main\n");
    return arg;
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "all";
    pthread_t t;
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (!strcmp(mode, "all")) {
        test_mutex_join_tls();
        test_condvar();
        test_barrier();
        test_detached_many();
        test_many_alive();
        test_spin();
        test_once_key_rwlock();
        test_timed();
        pthread_create(&t, NULL, timed_other, NULL);
        pthread_join(t, NULL);
        test_signals_cancel_pipe();
        test_robust();
        test_futex();
        test_process_signal();
        test_fork();
        return 0;
    }
    if (!strcmp(mode, "exit")) {
        pthread_create(&t, NULL, exiting, (void *)5L);
        for (;;)
            pause();
    }
    if (!strcmp(mode, "exec")) {
        pthread_create(&t, NULL, busy, NULL);
        pthread_create(&t, NULL, execing, argv);
        for (;;)
            sched_yield();
    }
    if (!strcmp(mode, "after-exec")) {
        printf("after exec tid is pid %d\n", syscall(SYS_gettid) == getpid());
        return 6;
    }
    if (!strcmp(mode, "mainexit")) {
        pthread_create(&t, NULL, last, NULL);
        pthread_exit(NULL);
    }
    if (!strcmp(mode, "segv")) {
        pthread_create(&t, NULL, busy, NULL);
        *(volatile int *)8 = 1;
    }
    if (!strcmp(mode, "deadlock")) {
        pthread_mutex_lock(&lock);
        pthread_create(&t, NULL, sleeper, &lock);
        pthread_join(t, NULL);
    }
    return 1;
}
