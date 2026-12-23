/* argv and envp; argv[0] is a host path, so it is not printed. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
    printf("argc %d\n", argc);
    for (int i = 1; i < argc; i++)
        printf("arg %d [%s] %zu\n", i, argv[i], strlen(argv[i]));
    for (char **e = environ; *e; e++)
        printf("env [%s]\n", *e);
    const char *foo = getenv("FOO");
    printf("FOO=%s HOME=%s\n", foo ? foo : "(unset)", getenv("HOME") ? "set" : "(unset)");
    setenv("ADDED", "later", 1);
    printf("ADDED=%s\n", getenv("ADDED"));
    return argc;
}
