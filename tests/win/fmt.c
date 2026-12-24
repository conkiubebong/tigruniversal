/* printf conversions. Built twice: with mingw's own formatter and with msvcrt.dll's
   (-D__USE_MINGW_ANSI_STDIO=0), which the runtime implements. Output must equal native. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static const double values[] = {
    0.0, -0.0, 1.0, -1.0, 0.5, 1.5, 2.5, 0.125, 1.005, 2.675, 100.0, 1234567.891, 1e15, 1e16,
    123456789012345678.0, 1e22, 1e23, 1e100, 1.7976931348623157e308, 4.9e-324, 2.2250738585072014e-308,
    1e-5, 1e-4, 0.0001234, 9.9999999, 0.99999999999999999, 3.141592653589793, -2.718281828459045, 1.0 / 3.0,
};

int main(void) {
    for (unsigned i = 0; i < sizeof values / sizeof values[0]; i++) {
        double v = values[i];
        printf("%f|%.0f|%.3f|%e|%.0e|%g|%.3g|%#g|%20.10f|%-14.4e|%+g|% f|%#.0f|%010.2f\n",
               v, v, v, v, v, v, v, v, v, v, v, v, v, v);
        printf("%.17g|%.20f|%E|%G\n", v, v, v, v);
    }
    printf("%d %i %u %x %X %o %c%c %%\n", -5, 123, 4294967295u, 0xdeadbeefu, 0xBEEFu, 511, 'o', 'k');
    printf("[%5d][%-5d][%05d][%+d][% d][%.5d][%8.3d][%.0d]\n", 42, 42, 42, 42, 42, 42, -7, 0);
    printf("[%#x][%#X][%#o][%#x][%#o]\n", 255, 255, 8, 0, 0);
    printf("%ld %lu %hd %hu\n", -123456L, 3000000000UL, 70000, 70000);
    printf("%I64d %I64u %I64x %lld\n", -9223372036854775807LL - 1, 18446744073709551615ULL, 0x123456789abcdefULL, 9000000000LL);
    printf("[%s][%10s][%-10s][%.2s][%*s][%-*s][%.*s]\n", "abc", "abc", "abc", "abc", 6, "x", 6, "y", 2, "zzz");
    printf("[%ls][%.2ls][%lc]\n", L"wide", L"wide", L'W');
    printf("%p %p\n", (void *)0, (void *)0x1234abcd);
    char buf[64];
    int n = sprintf(buf, "%d-%s", 12, "end");
    printf("%d %s\n", n, buf);
    memset(buf, '#', sizeof buf);
    n = _snprintf(buf, 4, "%s", "abcdefgh");
    printf("%d %.5s\n", n, buf);
    n = _snprintf(buf, 4, "%s", "abcd");
    printf("%d %.5s\n", n, buf);
    n = _snprintf(buf, 16, "%s", "abcd");
    printf("%d %s\n", n, buf);
    fprintf(stdout, "%8.3f|\n", -3.14159);
    int w = printf("%s", "count");
    printf(" %d\n", w);
    printf("%s\n", (char *)NULL);
    printf("%f %f %f\n", strtod("  -12.5e2xyz", 0), atof(".5"), atof("junk"));
    printf("%ld %ld %ld %lu %d\n", strtol("  0x7fffffffff", 0, 16), strtol("-99999999999", 0, 10), strtol("077", 0, 0), strtoul("-1", 0, 10), atoi(" -42abc"));
    char *end;
    long r = strtol("123abc", &end, 10);
    printf("%ld %s\n", r, end);
    return 0;
}
