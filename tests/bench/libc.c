/* libc work: formatting, string functions, floating point. */
#include <stdio.h>
#include <string.h>

int main(void) {
    char buf[256], big[4096];
    unsigned long h = 0;
    double sum = 0.0;
    for (int i = 0; i < 20000; i++) {
        int n = snprintf(buf, sizeof buf, "item %d of %08x [%s]", i, i * 2654435761u, "text");
        memcpy(big + (i % 3000), buf, (size_t)n + 1);
        h = h * 31 + strlen(big + (i % 3000)) + (unsigned long)(strchr(buf, '[') - buf);
        sum += (double)i / (double)(i + 1) * 1.5;
    }
    printf("libc %lu %.6f\n", h, sum);
    return 0;
}
