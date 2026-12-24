/* A small C program using the usual parts of the C runtime. Output must equal native. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int compare(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static void bye(void) { puts("bye"); }

__thread int tls_value = 7;

__attribute__((constructor)) static void before(void) { fputs("constructor\n", stdout); }

int main(int argc, char **argv) {
    char line[256];
    char word[32];
    int lines = 0, number = 0;
    atexit(bye);
    for (int i = 1; i < argc; i++)
        printf("argument [%s]\n", argv[i]);

    int *v = calloc(1000, sizeof *v);
    for (int i = 0; i < 1000; i++)
        v[i] = rand() % 1000;
    qsort(v, 1000, sizeof *v, compare);
    int key = v[500];
    int *hit = bsearch(&key, v, 1000, sizeof *v, compare);
    v = realloc(v, 8000);
    printf("%d %d %d\n", v[0], v[999], hit ? *hit : -1);

    while (fgets(line, sizeof line, stdin)) {
        lines++;
        fputs(line, stdout);
    }
    printf("lines=%d\n", lines);
    sscanf("42 hello", "%d %31s", &number, word);
    printf("%d %s %zu %c %c\n", number, word, strlen(word), toupper(word[0]), isdigit('3') ? 'y' : 'n');
    printf("%.6f %.6f %.6f %.6f %.6f\n", sin(1.0), cos(1.0), sqrt(2.0), pow(2.0, 0.5), log(10.0));
    printf("%.6f %.6f %.1f %.1f %.6f %.6f\n", exp(1.0), atan2(1.0, 1.0), floor(-2.5), ceil(-2.5), fmod(7.5, 2.0), fabs(-1.5));
    printf("%ld %lu %lld %llu\n", strtol("-0x1f", 0, 0), strtoul("4000000000", 0, 10), atoll("-9000000000000"), 18446744073709551615ULL);

    FILE *f = fopen("work/out.txt", "w");
    if (!f) {
        perror("open");
        return 2;
    }
    fprintf(f, "a %d\nb %s\n", 1, "two");
    fclose(f);
    f = fopen("work/out.txt", "rb");
    fseek(f, 0, SEEK_END);
    printf("size=%ld\n", ftell(f));
    rewind(f);
    size_t got = fread(line, 1, sizeof line, f);
    printf("got=%zu eof=%d\n", got, feof(f) != 0);
    fclose(f);
    f = fopen("work/out.txt", "a+");
    fputs("c\n", f);
    fseek(f, 0, SEEK_SET);
    while (fgets(line, sizeof line, f))
        printf("<%s", line);
    fclose(f);
    printf("remove=%d again=%d\n", remove("work/out.txt"), remove("work/out.txt"));
    perror("remove");
    printf("open=%d\n", fopen("work/out.txt", "r") != NULL);
    perror("missing");

    tls_value++;
    printf("tls=%d time=%d clock=%d\n", tls_value, time(0) > 0, clock() >= 0);
    char *copy = strdup("abc,def,,g");
    for (char *t = strtok(copy, ","); t; t = strtok(NULL, ","))
        printf("{%s}", t);
    printf("\n%s %s\n", strstr("haystack", "st"), strrchr("a/b/c", '/'));
    printf("%s\n", getenv("NO_SUCH_VARIABLE") ? "set" : "unset");
    fprintf(stderr, "to stderr %d\n", argc);
    free(v);
    free(copy);
    return 0;
}
