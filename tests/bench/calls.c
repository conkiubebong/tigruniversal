/* Calls, returns, stack traffic and indirect calls. */
#include <stdio.h>

__attribute__((noinline)) static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
__attribute__((noinline)) static int inc(int x) { return x + 1; }
__attribute__((noinline)) static int dbl(int x) { return x * 2; }

int main(void) {
    int (*volatile f[2])(int) = { inc, dbl };
    unsigned acc = 0;
    for (int i = 0; i < 300000; i++) acc += (unsigned)f[i & 1](i);
    printf("calls %d %u\n", fib(27), acc);
    return 0;
}
