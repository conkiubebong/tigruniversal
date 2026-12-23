/* The guest program of the FFI differential test. Built twice with the musl wrapper:
 *   native: linked with hostlib.c and libm (the Linux oracle);
 *   -DTU_GUEST: every function is a stub that reaches the Windows host through tigruniversal. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include "api.h"

#ifdef TU_GUEST
#include <sys/syscall.h>
#define TU_BIND 0x54490000L
#define TU_CALL 0x54491000u
/* `syscall` destroys rcx, so the fourth argument moves to r10. */
#define STUB(name) unsigned ffi_nr_##name = 0xffffu; \
    __asm__(".text\n.globl " #name "\n" #name ":\n mov %rcx,%r10\n mov ffi_nr_" #name "(%rip),%eax\n syscall\n ret\n");
#define F(lib, name, sig) STUB(name)
#include "imports.h"
#undef F
static void bind_all(void) {
    long id;
#define F(lib, name, sig) id = syscall(TU_BIND, lib "!" #name, sig); \
    if (id < 0) printf("bind %s failed\n", #name); else ffi_nr_##name = TU_CALL + (unsigned)id;
#include "imports.h"
#undef F
}
#endif

static int order;
static int32_t add_cb(int32_t a, int32_t b) { return a * 10 + b + order; }
static int64_t six_cb(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f) {
    printf("six %lld %lld %lld %lld %lld %lld\n", (long long)a, (long long)b, (long long)c,
           (long long)d, (long long)e, (long long)f); /* a system call inside a callback */
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f;
}
static int32_t visit_cb(int32_t v) { return fx_add(v, 100); } /* nested host call */
static int32_t by_value(const void *a, const void *b) {
    int32_t x, y;
    memcpy(&x, a, 4);
    memcpy(&y, b, 4);
    return x < y ? -1 : x > y;
}

static unsigned long long bits(double v) {
    unsigned long long u;
    memcpy(&u, &v, 8);
    return u;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
#ifdef TU_GUEST
    bind_all();
#endif
    printf("add %d %d\n", fx_add(40, 2), fx_add(2147483647, 1));
    printf("sum10 %lld\n", (long long)fx_sum10(1, -2, 3, -4, 5, -6, 7, -8, 9, 1000000000000LL));
    printf("narrow %lld\n", (long long)fx_narrow(-5, 250, -30000, 4000000000u));
    printf("fbits %llx\n", (unsigned long long)fx_fbits(1.5, -7, 2.25, -3.125, 1e300, 0.1));

    uint8_t buf[64];
    memset(buf, 0, sizeof buf);
    fx_fill(buf, 40, 9);
    printf("fill %llu guard %u\n", (unsigned long long)fx_checksum(buf, 40), buf[40]);
    char text[] = "mixed Case 123 tail";
    fx_upper(text, 10);
    printf("upper %s len %d\n", text, fx_strlen(text));

    void *c = fx_counter_new(100);
    fx_counter_next(c);
    printf("counter %lld null %d\n", (long long)fx_counter_next(c), c == 0);
    fx_counter_free(c);

    struct point p = {3, -4}, q = {-100000, 7};
    printf("dot %lld\n", (long long)fx_point_dot(p, q));
    struct point m = fx_point_make(10, -10);
    printf("make %d %d\n", m.x, m.y);
    struct pair f = {1.25f, -2.5f};
    f = fx_pair_swap(f);
    printf("pair %g %g\n", f.a, f.b);
    struct vec v = {3.5, -7.25};
    v = fx_vec_swap(v);
    printf("vec %g %g\n", v.x, v.y);
    struct record r = {41, 2.75, 0x1234};
    struct record n = fx_record_next(r, 1);
    printf("record %lld %g %d\n", (long long)n.id, n.weight, n.flags);

    order = 1;
    printf("apply %lld\n", (long long)fx_apply(add_cb, 3, 4));
    printf("spread %lld\n", (long long)fx_spread(six_cb, 10));
    int32_t items[8] = {5, -3, 12, 0, 7, -20, 12, 1};
    printf("visit %d\n", fx_visit(items, 8, visit_cb));
    printf("max %llu\n", (unsigned long long)fx_max_index(items, 8, 4, by_value));
    qsort(items, 8, 4, by_value);
    printf("sorted");
    for (int i = 0; i < 8; i++) printf(" %d", items[i]);
    printf("\n");

    printf("pow %llx\n", bits(pow(1.7, 3.0)));
    printf("ldexp %llx\n", bits(ldexp(0.75, -4)));
    printf("sqrtf %.9g powf %.9g\n", sqrtf(2.0f), powf(2.0f, 10.0f));

#ifdef TU_GUEST
    if (argc > 1 && strcmp(argv[1], "deny") == 0) {
        long d = syscall(TU_BIND, "crt!system", "(cstr)->i32"); printf("deny %ld %d\n", d, errno);
        d = syscall(TU_BIND, "fx!fx_add", "(i64,i64)->i64"); printf("mismatch %ld %d\n", d, errno);
        printf("unbound %ld\n", syscall(TU_CALL + 200, 0));
        long st, rax;
        /* a bad output pointer and an oversized length are refused before the call */
        register long nr __asm__("rax") = ffi_nr_fx_fill;
        __asm__ volatile("syscall" : "+a"(nr), "=c"(st) : "D"(8L), "S"(16L), "d"(1L) : "r11", "memory");
        printf("badptr %ld %ld\n", nr, st);
        nr = ffi_nr_fx_fill;
        __asm__ volatile("syscall" : "+a"(nr), "=c"(st) : "D"(buf), "S"(-1L), "d"(1L) : "r11", "memory");
        printf("badlen %ld %ld\n", nr, st);
        rax = ffi_nr_fx_counter_next;
        __asm__ volatile("syscall" : "+a"(rax), "=c"(st) : "D"(c) : "r11", "memory");
        printf("stale handle %ld %ld\n", rax, st);
    }
#endif
    return 0;
}

