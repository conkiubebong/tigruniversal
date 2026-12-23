/* stdio formatting and number parsing. */
#include <errno.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    printf("%d %i %u %x %X %o %c %s %%\n", -42, 7, 3000000000u, 255, 255, 8, 'z', "str");
    printf("%lld %llu %zu %td\n", -9223372036854775807LL - 1, 18446744073709551615ULL, (size_t)12345, (ptrdiff_t)-5);
    printf("[%8d][%-8d][%08d][%+d][% d][%#x]\n", 42, 42, 42, 42, 42, 42);
    printf("[%*d][%.*s][%10.4s][%-6s|\n", 6, 9, 3, "abcdef", "abcdef", "ab");
    volatile double v[] = {0.0, -0.0, 1.5, 3.14159265358979, -2.5, 1e-7, 1e21, 123456789.0, 0.1, 1.0 / 3.0};
    for (int i = 0; i < 10; i++)
        printf("%f %.3f %g %e %.17g %a\n", v[i], v[i], v[i], v[i], v[i], v[i]);
    volatile double zero = 0.0;
    printf("%f %f %g\n", 1.0 / zero, -1.0 / zero, fabs(zero / zero));
    printf("[%10.3f][%-10.2f][%010.4f]\n", v[3], v[4], v[2]);
    printf("%.0f %.0f %.0f %.0f\n", 0.5, 1.5, 2.5, -2.5);
    printf("%Lf %.20Lg\n", (long double)v[3], (long double)1 / 3);

    const char *nums[] = {"3.25", "-1e3", "0x1.8p1", "inf", "nan", "  42abc", "1e400", "4.9e-324", "abc"};
    for (int i = 0; i < 9; i++) {
        char *end;
        errno = 0;
        double d = strtod(nums[i], &end);
        printf("strtod %s -> %.17g used %d range %d\n", nums[i], d, (int)(end - nums[i]), errno == ERANGE);
    }
    printf("%ld %lu %ld %d %lld\n", strtol("-0x1f", 0, 0), strtoul("4294967296", 0, 10), strtol("077", 0, 0), atoi(" -12x"), strtoll("99999999999999999999", 0, 10));
    printf("float %.7f %.9g\n", (double)strtof("1.1", 0), (double)(float)v[9]);

    int a, b;
    char word[16];
    float f;
    int got = sscanf("12 hello 3.5 0x10", "%d %15s %f %i", &a, word, &f, &b);
    printf("sscanf %d: %d %s %g %d\n", got, a, word, (double)f, b);

    char buf[32];
    int need = snprintf(buf, 8, "%s-%d", "truncated", 5);
    printf("snprintf %d [%s]\n", need, buf);
    fputs("fputs line\n", stdout);
    putchar('p');
    putchar('\n');
    fprintf(stderr, "to stderr %d\n", 1);
    for (int i = 0; i < 3000; i++)
        printf("%d%c", i, i % 20 == 19 ? '\n' : ' ');
    fflush(stdout);
    static char big[70000];
    memset(big, 'x', sizeof big - 1);
    puts(big);
    return 0;
}
