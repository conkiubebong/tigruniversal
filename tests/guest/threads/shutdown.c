/* Process end with threads still alive in various states. argv[1]: return, exit, _exit,
 * main-exit, abort, segv, fatal. */
#include "common.h"

static pthread_mutex_t held = PTHREAD_MUTEX_INITIALIZER, idle_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t never = PTHREAD_COND_INITIALIZER;
static sem_t ready;
static int fds[2];
static const char *mode;

static void *on_mutex(void *arg) { sem_post(&ready); pthread_mutex_lock(&held); return arg; }
static void *on_cond(void *arg) {
    pthread_mutex_lock(&idle_lock);
    sem_post(&ready);
    for (;;) pthread_cond_wait(&never, &idle_lock);
    return arg;
}
static void *on_read(void *arg) { char c; sem_post(&ready); if (read(fds[0], &c, 1)) { } return arg; }
static void *on_sleep(void *arg) { sem_post(&ready); msleep(1000000); return arg; }
static void *on_spin(void *arg) { sem_post(&ready); for (;;) __asm__ volatile("" ::: "memory"); return arg; }

static void at_exit(void) { printf("atexit ran\n"); }

static void *finisher(void *arg) {
    msleep(30);
    printf("worker ends the process: %s\n", mode);
    if (!strcmp(mode, "exit")) exit(7);
    if (!strcmp(mode, "_exit")) _exit(9);
    if (!strcmp(mode, "abort")) abort();
    if (!strcmp(mode, "segv")) { int *volatile bad = (int *)16; *bad = 1; }
    if (!strcmp(mode, "fatal")) { raise(SIGTERM); msleep(1000); }
    return arg;
}

static void *last(void *arg) {
    OK(pthread_join(*(pthread_t *)arg, NULL));
    msleep(20);
    printf("last thread after main left\n");
    return NULL;
}

int main(int argc, char **argv) {
    static pthread_t self;
    pthread_t t;
    void *(*states[])(void *) = { on_mutex, on_cond, on_read, on_sleep, on_spin };
    CHECK(argc == 2);
    mode = argv[1];
    atexit(at_exit);
    if (!strcmp(mode, "main-exit")) {
        self = pthread_self();
        OK(pthread_create(&t, NULL, last, &self));
        printf("main leaving\n");
        pthread_exit(NULL);
    }
    CHECK(pipe(fds) == 0 && sem_init(&ready, 0, 0) == 0);
    OK(pthread_mutex_lock(&held));
    for (int i = 0; i < 5; i++) OK(pthread_create(&t, NULL, states[i], NULL));
    for (int i = 0; i < 5; i++) CHECK(sem_wait(&ready) == 0);
    if (!strcmp(mode, "return")) {
        printf("main returns\n");
        return 5;
    }
    OK(pthread_create(&t, NULL, finisher, NULL));
    OK(pthread_join(t, NULL));
    printf("FAIL process survived\n");
    return 99;
}
