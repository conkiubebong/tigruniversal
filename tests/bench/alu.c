/* Register ALU, multiply, shifts and branches. */
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    unsigned long n = argc > 1 ? strtoul(argv[1], 0, 10) : 3000000;
    unsigned long x = 88172645463325252UL, h = 0;
    for (unsigned long i = 0; i < n; i++) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        if (x & 1) h += x * 1099511628211UL;
        else h ^= (x >> 3) + i;
    }
    printf("alu %lu\n", h);
    return 0;
}
