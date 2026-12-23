/* Shared object for dyn.c: constructor, destructor, TLS and a callback into the executable. */
#include <stdio.h>

__thread int lib_tls = 41;
__thread char lib_tls_zero[4096];
static int constructed;

__attribute__((constructor)) static void start(void) { constructed = 1; }
__attribute__((destructor)) static void stop(void) { puts("lib destructor"); }

int lib_state(void)
{
    lib_tls_zero[4095]++;
    return constructed * 1000 + ++lib_tls + lib_tls_zero[4095];
}

void lib_apply(void (*f)(int), int n)
{
    for (int i = 0; i < n; i++)
        f(i * i);
}
