/* Ways a process ends; the mode is argv[1]. */
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void first(void) { printf("atexit first\n"); }
static void second(void) { printf("atexit second\n"); }
__attribute__((destructor)) static void destroy(void) { printf("destructor\n"); }
__attribute__((constructor)) static void construct(void) { printf("constructor\n"); }
static void on_abort(int sig) { printf("handler %d\n", sig); fflush(stdout); }

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "return";
    atexit(first);
    atexit(second);
    printf("main %s\n", mode);
    if (!strcmp(mode, "return"))
        return 3;
    if (!strcmp(mode, "exit"))
        exit(259);
    fflush(stdout);
    if (!strcmp(mode, "_exit"))
        _exit(5);
    if (!strcmp(mode, "abort"))
        abort();
    if (!strcmp(mode, "handled-abort")) {
        signal(SIGABRT, on_abort);
        abort();
    }
    if (!strcmp(mode, "assert"))
        assert(argc == 100);
    if (!strcmp(mode, "raise"))
        raise(SIGTERM);
    if (!strcmp(mode, "kill"))
        kill(getpid(), SIGINT);
    if (!strcmp(mode, "segv"))
        *(volatile int *)8 = 1;
    if (!strcmp(mode, "fpe")) {
        volatile int zero = 0;
        printf("%d\n", argc / zero);
    }
    return 9;
}
