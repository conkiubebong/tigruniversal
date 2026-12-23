/* musl's printf, scanf, strtod and libm: long double (x87) and double (SSE) paths, with fenv. */
#include <complex.h>
#include <fenv.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t seed = 12345;
static uint64_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }

static double rd(void)
{
    union { uint64_t u; double d; } x;
    x.u = rnd();
    if (rnd() & 1) x.d = (double)(int64_t)(rnd() % 2000001 - 1000000) / ((rnd() & 7) + 1) / 1000.0;
    return x.d;
}

static void text(const char *s)
{
    double d;
    float f;
    long double l;
    char *e1, *e2, *e3;
    d = strtod(s, &e1);
    f = strtof(s, &e2);
    l = strtold(s, &e3);
    printf("parse %-28s %a %a %La %d %d %d | %.17g %.9g %.21Lg\n", s, d, f, l, (int)(e1 - s), (int)(e2 - s),
           (int)(e3 - s), d, f, l);
}

#define F1(fn) do { double r = fn(x); float rf = fn##f((float)x); long double rl = fn##l((long double)x); \
    printf(#fn " %a -> %a %a %La\n", x, r, (double)rf, rl); } while (0)
#define F2(fn) do { printf(#fn " %a %a -> %a %a %La\n", x, y, fn(x, y), (double)fn##f((float)x, (float)y), \
    fn##l((long double)x, (long double)y)); } while (0)

int main(void)
{
    static const double special[] = {0.0, -0.0, 1.0, -1.0, 0.5, 2.5, -2.5, 1e-310, 4.9e-324, 1e308, -1e308,
                                     1.0 / 3.0, 100.0, 1e22, 123456789.125, 3.141592653589793, 710.0, -746.0};
    static const char *strings[] = {"0", "-0", "1.5", "3.14159265358979323846264338", "1e400", "-1e400", "1e-400",
                                    "4.9406564584124654e-324", "2.2250738585072011e-308", "0x1.8p+3", "inf", "-infinity",
                                    "nan", "nan(123)", "  +42abc", "9007199254740993", "1.7976931348623159e308",
                                    "0.000000000000000000000000000000000001", "1e4932", "1.18973149535723176502e4932", "."};
    int i, n = sizeof special / sizeof special[0];
    jmp_buf jb;

    for (i = 0; i < n + 60; i++) {
        double x = i < n ? special[i] : rd();
        long double l = (long double)x * 1.0000000001L;
        printf("fmt %f %.3f %e %g %a %10.4f|%-12.2e| %+.0f %#g %.20f\n", x, x, x, x, x, x, x, x, x, x);
        printf("fmtL %Lf %Le %Lg %La %.25Lg\n", l, l, l, l, l / 7.0L);
    }
    printf("limits %a %a %La %La %.21Lg %.21Lg\n", DBL_MIN, FLT_MAX, LDBL_MAX, LDBL_MIN, LDBL_EPSILON, LDBL_MAX);
    printf("special %f %f %F %Lf %g %e\n", INFINITY, -NAN, INFINITY, (long double)-INFINITY, NAN, 0.0 / -1.0);
    for (i = 0; i < (int)(sizeof strings / sizeof strings[0]); i++) text(strings[i]);
    {
        double d; float f; long double l; int k;
        int got = sscanf("3.25e2 -7.5 0x10p-2 99", "%lf %f %Lf %d", &d, &f, &l, &k);
        printf("sscanf %d %a %a %La %d atof %a\n", got, d, f, l, k, atof("-12.375"));
    }
    for (i = 0; i < n + 40; i++) {
        double x = i < n ? special[i] : rd();
        double y = i < n ? special[(i * 5 + 3) % n] : rd();
        double ip;
        long double ipl;
        int e, q;
        F1(sqrt); F1(sin); F1(cos); F1(tan); F1(atan); F1(exp); F1(log); F1(log2); F1(log10); F1(log1p);
        F1(expm1); F1(exp2); F1(floor); F1(ceil); F1(trunc); F1(round); F1(rint); F1(nearbyint); F1(fabs);
        F1(cbrt); F1(asin); F1(acos); F1(sinh); F1(cosh); F1(tanh); F1(asinh); F1(acosh); F1(atanh);
        F1(erf); F1(erfc); F1(lgamma); F1(tgamma); F1(logb);
        F2(pow); F2(atan2); F2(fmod); F2(remainder); F2(hypot); F2(fmax); F2(fmin); F2(fdim); F2(copysign); F2(nextafter);
        printf("misc %a %a %a", frexp(x, &e), ldexp(x, 7), modf(x, &ip));
        printf(" %d %a %a", e, ip, fma(x, y, 0.5));
        printf(" %Lf %La", modfl((long double)x * 3, &ipl), fmal((long double)x, (long double)y, 1.0L));
        printf(" %La %a %d", ipl, remquo(x, y, &q), isfinite(y) && y != 0 && isfinite(x) ? q & 7 : 0);
        printf(" %d %d %d %d %d\n", fpclassify(x), signbit(x) != 0, isnan(y), isinf(y), ilogb(x));
        if (fabs(x) < 1e15)
            printf("int %ld %lld %ld %lld %ld %d\n", lrint(x), llrint(x), lround(x), llround(x), lrintl(x), (int)x);
    }
    {
        double complex z = 1.5 - 2.25 * I;
        double complex w = csqrt(z) * cexp(z) / clog(z) + cpow(z, 0.5);
        long double complex zl = z;
        printf("complex %a %a %a %La\n", creal(w), cimag(w), cabs(w), cabsl(csqrtl(zl) * zl));
    }
    {
        static const int modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
        volatile double one = 1.0, three = 3.0, tiny = 1e-308, zero = 0.0, big = 1e308;
        volatile long double onel = 1.0L, threel = 3.0L;
        for (i = 0; i < 4; i++) {
            fenv_t env;
            fegetenv(&env);
            fesetround(modes[i]);
            feclearexcept(FE_ALL_EXCEPT);
            printf("round %d %d: %a %a %La %a %f %.0f %.0f %ld %La\n", i, fegetround() == modes[i], one / three,
                   -one / three, onel / threel, (double)(float)(one / three), 2.0 / 3.0, 2.5, -2.5, lrint(2.5),
                   sqrtl(2.0L));
            printf("flags after inexact %x\n", fetestexcept(FE_ALL_EXCEPT));
            feclearexcept(FE_ALL_EXCEPT);
            printf("results %a %a %a\n", one / zero, tiny / big, big * big);
            printf("flags %x\n", fetestexcept(FE_ALL_EXCEPT));
            feraiseexcept(FE_INVALID);
            printf("raised %x\n", fetestexcept(FE_INVALID));
            fesetenv(&env);
            printf("restored %d %x\n", fegetround() == FE_TONEAREST, fetestexcept(FE_ALL_EXCEPT));
        }
        fesetround(FE_TONEAREST);
        feholdexcept(&(fenv_t){0});
        feupdateenv(FE_DFL_ENV);
        printf("env ok %x\n", fetestexcept(FE_ALL_EXCEPT));
    }
    if (!setjmp(jb)) longjmp(jb, 7);
    printf("done %d\n", (int)sizeof(long double));
    return 0;
}
