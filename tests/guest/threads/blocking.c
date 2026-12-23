/* A thread blocked in the kernel must not stop the others: pipes, sleep, poll, waitpid. */
#include "common.h"
#include <poll.h>

static int up[2], down[2];
static int order[3], finished;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static void *echo(void *arg) {
    char c;
    while (read(up[0], &c, 1) == 1) {
        c ^= 32;
        CHECK(write(down[1], &c, 1) == 1);
    }
    close(down[1]);
    return arg;
}

static void *sleeper(void *arg) {
    int ms = (int)(intptr_t)arg;
    msleep(ms);
    pthread_mutex_lock(&lock);
    order[finished++] = ms;
    pthread_mutex_unlock(&lock);
    return NULL;
}

static void *flood(void *arg) {
    static char block[4096];
    for (int i = 0; i < 128; i++) {   /* 512 KiB, far beyond the pipe buffer: blocks */
        memset(block, i, sizeof block);
        for (size_t off = 0; off < sizeof block; ) {
            ssize_t n = write(up[1], block + off, sizeof block - off);
            CHECK(n > 0);
            off += n;
        }
    }
    close(up[1]);
    return arg;
}

static void *reap(void *arg) {
    int status;
    CHECK(waitpid((pid_t)(intptr_t)arg, &status, 0) == (pid_t)(intptr_t)arg);
    CHECK(WIFEXITED(status));
    return (void *)(intptr_t)WEXITSTATUS(status);
}

int main(void) {
    pthread_t t[3];
    char reply[16] = { 0 };
    CHECK(pipe(up) == 0 && pipe(down) == 0);
    OK(pthread_create(&t[0], NULL, echo, NULL));
    for (int i = 0; i < 6; i++) {
        CHECK(write(up[1], &"thread"[i], 1) == 1);
        CHECK(read(down[0], &reply[i], 1) == 1);
    }
    close(up[1]);
    OK(pthread_join(t[0], NULL));
    CHECK(read(down[0], reply + 6, 1) == 0);
    printf("echo %s\n", reply);
    close(up[0]);
    close(down[0]);

    int delays[3] = { 240, 20, 130 };
    struct timespec begin;
    clock_gettime(CLOCK_MONOTONIC, &begin);
    for (int i = 0; i < 3; i++) OK(pthread_create(&t[i], NULL, sleeper, (void *)(intptr_t)delays[i]));
    for (int i = 0; i < 3; i++) OK(pthread_join(t[i], NULL));
    CHECK(elapsed_ms(&begin) >= 200);
    printf("sleep order %d %d %d\n", order[0], order[1], order[2]);

    CHECK(pipe(up) == 0);
    OK(pthread_create(&t[0], NULL, flood, NULL));
    msleep(30);
    long total = 0, sum = 0;
    for (;;) {
        unsigned char buf[3000];
        struct pollfd p = { up[0], POLLIN, 0 };
        CHECK(poll(&p, 1, -1) == 1);
        ssize_t n = read(up[0], buf, sizeof buf);
        CHECK(n >= 0);
        if (!n) break;
        for (ssize_t i = 0; i < n; i++) sum += buf[i];
        total += n;
    }
    OK(pthread_join(t[0], NULL));
    printf("flood %ld bytes sum %ld\n", total, sum);
    close(up[0]);

    int p[2];
    CHECK(pipe(p) == 0);
    pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        char c;
        close(p[1]);
        CHECK(read(p[0], &c, 1) == 1);
        _exit(c);
    }
    close(p[0]);
    void *status;
    OK(pthread_create(&t[0], NULL, reap, (void *)(intptr_t)child));
    msleep(30);
    char code = 42;
    CHECK(write(p[1], &code, 1) == 1);   /* main runs while the other thread waits */
    OK(pthread_join(t[0], &status));
    printf("child status %ld\n", (long)(intptr_t)status);
    return 0;
}
