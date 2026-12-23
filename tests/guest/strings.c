/* String and ctype functions. */
#define _GNU_SOURCE
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>

int main(void) {
    char a[256];
    for (int i = 0; i < 255; i++)
        a[i] = 'a' + i % 26;
    a[255] = 0;
    unsigned long long h = 0;
    for (int off = 0; off < 17; off++)
        for (int n = 0; n < 70; n += 3) {
            char b[256];
            memset(b, '.', sizeof b);
            memcpy(b + off, a + n % 13, n);
            memmove(b + off + 3, b + off, n);
            b[255] = 0;
            h = h * 131 + strlen(b) + (memcmp(a, b, n + 1) > 0) + strnlen(b + off, n);
            for (int k = 0; k < 90; k++)
                h = h * 33 + (unsigned char)b[k];
        }
    printf("mem %llu\n", h);
    const char *s = "the quick brown fox jumps over the lazy dog";
    printf("%td %td %td\n", strchr(s, 'q') - s, strrchr(s, 'o') - s, strstr(s, "jumps") - s);
    printf("%zu %zu %s\n", strspn(s, "eht "), strcspn(s, "xz"), strpbrk(s, "zy"));
    printf("%d %d %d %d\n", strcmp("abc", "abd") < 0, strncmp("abc", "abd", 2), strcasecmp("HeLLo", "hello"), strncasecmp("ABx", "aby", 2));
    printf("%s|%d\n", strcasestr(s, "BROWN"), memchr(s, 'z', strlen(s)) != 0);
    char t[64] = "a,b;;c d";
    char *save;
    for (char *p = strtok_r(t, ",; ", &save); p; p = strtok_r(0, ",; ", &save))
        printf("<%s>", p);
    printf("\n");
    char *d = calloc(1, 64);
    strcpy(d, "Mixed Case 123!");
    for (char *p = d; *p; p++)
        *p = isupper((unsigned char)*p) ? tolower((unsigned char)*p) : toupper((unsigned char)*p);
    strncat(d, " tail-end", 5);
    printf("%s\n", d);
    free(d);
    wchar_t w[32];
    printf("wide %zu %zu\n", mbstowcs(w, "wide string", 32), wcslen(w));
    return 0;
}
