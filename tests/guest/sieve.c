/* Freestanding integer guest: built by gcc (oracle tool only), run natively and under tigruniversal.
   gcc -O2 -static -nostdlib -ffreestanding -fno-stack-protector -mgeneral-regs-only -o sieve sieve.c */
typedef unsigned long u64;

static long sys3(long n, long a, long b, long c) {
    long r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
    return r;
}

static void put(u64 v) {
    char buf[24];
    int i = 23;
    buf[i] = '\n';
    do { buf[--i] = '0' + v % 10; v /= 10; } while (v);
    sys3(1, 1, (long)(buf + i), 24 - i);
}

static unsigned char composite[200000];

__attribute__((force_align_arg_pointer)) void _start(void) {
    u64 count = 0, hash = 14695981039346656037UL;
    for (u64 i = 2; i < sizeof composite; i++) {
        if (composite[i]) continue;
        count++;
        hash = (hash ^ i) * 1099511628211UL;
        for (u64 j = i * i; j < sizeof composite; j += i) composite[j] = 1;
    }
    put(count);
    put(hash);
    put((u64)(((__int128)(long)hash * -12345) >> 64));
    put((u64)((long)hash / -7));
    sys3(60, (long)(count & 127), 0, 0);
}
