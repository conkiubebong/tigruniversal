/* The process ends while threads spin and hold mappings: exit, abort, a fault, exec.
   usage: ending exit|abort|segv|exec */
#include "../threads/common.h"
#include <sys/mman.h>

static volatile long ready;
static volatile long *nowhere;

static void *spin(void *arg) {
    long local[64] = {0};
    __atomic_fetch_add((long *)&ready, 1, __ATOMIC_SEQ_CST);
    for (long i = 0;; i++) local[i % 64] += i;
    return arg;
}

static void *mapper(void *arg) {
    __atomic_fetch_add((long *)&ready, 1, __ATOMIC_SEQ_CST);
    for (;;) {
        void *p = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p != MAP_FAILED) munmap(p, 8192);
    }
    return arg;
}

int main(int argc, char **argv) {
    const char *how = argc > 1 ? argv[1] : "exit";
    if (strcmp(how, "done") == 0) {
        printf("exec done\n");
        return 6;
    }
    pthread_t t;
    for (int i = 0; i < 6; i++) OK(pthread_create(&t, NULL, i == 0 ? mapper : spin, NULL));
    while (ready < 6) sched_yield();
    printf("%s with 6 threads running\n", how);
    if (strcmp(how, "abort") == 0) abort();
    if (strcmp(how, "segv") == 0) *nowhere = 1;
    if (strcmp(how, "exec") == 0) {
        execl("/proc/self/exe", "ending", "done", (char *)NULL);
        CHECK(0);
    }
    exit(3);
}
