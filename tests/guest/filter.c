/* stdin filter: line input, block input and end of file. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(void) {
    char line[128];
    for (int i = 0; i < 3 && fgets(line, sizeof line, stdin); i++) {
        for (char *p = line; *p; p++)
            *p = toupper((unsigned char)*p);
        fputs(line, stdout);
    }
    int number, sum = 0;
    while (scanf("%d", &number) == 1)
        sum += number;
    printf("sum %d\n", sum);
    static unsigned char block[5000];
    unsigned long long count = 0, hash = 1469598103934665603ULL;
    size_t got;
    while ((got = fread(block, 1, sizeof block, stdin)) > 0)
        for (size_t i = 0; i < got; i++, count++)
            hash = (hash ^ block[i]) * 1099511628211ULL;
    printf("rest %llu %llx eof %d error %d\n", count, hash, feof(stdin) != 0, ferror(stdin) != 0);
    printf("again %zd\n", read(0, block, 10));
    return 0;
}
