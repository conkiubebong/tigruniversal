/* setjmp/longjmp and sigsetjmp/siglongjmp. */
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>

static jmp_buf env;

static void deep(int n) {
    if (n == 0)
        longjmp(env, 7);
    volatile char pad[64];
    pad[0] = (char)n;
    deep(n - 1);
    printf("not reached %d\n", pad[0]);
}

int main(void) {
    volatile int count = 0;
    int value = setjmp(env);
    printf("setjmp %d count %d\n", value, count);
    if (++count < 4)
        deep(count * 10);
    if (setjmp(env) == 0)
        longjmp(env, 0);
    else
        printf("zero became one\n");

    sigset_t block, now;
    sigemptyset(&block);
    sigaddset(&block, SIGUSR1);
    sigjmp_buf s;
    if (sigsetjmp(s, 1) == 0) {
        sigprocmask(SIG_BLOCK, &block, 0);
        siglongjmp(s, 1);
    }
    sigprocmask(SIG_BLOCK, 0, &now);
    printf("mask restored %d\n", !sigismember(&now, SIGUSR1));
    return 0;
}
