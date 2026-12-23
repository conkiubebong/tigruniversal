/* Dynamic linking: DT_NEEDED, dlopen, relocations, TLS in executable and library, auxv. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <unistd.h>

extern __thread int lib_tls;
int lib_state(void);
void lib_apply(void (*f)(int), int n);

__thread int own_tls = 7;
__thread long own_zero[16];
static const char *const words[] = { "one", "two", "three" };
static int total;

static void add(int v) { total += v; }
static void bye(void) { puts("atexit"); }

int main(int argc, char **argv)
{
    atexit(bye);
    printf("argc %d %s\n", argc, argc > 1 ? argv[1] : "-");
    int a = lib_state();
    int b = lib_state();
    printf("lib %d %d tls %d\n", a, b, lib_tls);
    own_zero[15] += own_tls++;
    printf("tls %d %ld\n", own_tls, own_zero[15]);
    lib_apply(add, 10);
    printf("callback %d\n", total);
    for (int i = 0; i < 3; i++)
        printf("%s%c", words[i], i == 2 ? '\n' : ' ');

    printf("phdr %d entry %d base %d\n", getauxval(AT_PHDR) != 0, getauxval(AT_ENTRY) != 0,
           getauxval(AT_BASE) != 0);
    const Elf64_Phdr *ph = (const Elf64_Phdr *)getauxval(AT_PHDR);
    printf("phnum %lu first %u pagesz %lu secure %lu\n", getauxval(AT_PHNUM), ph[0].p_type,
           getauxval(AT_PAGESZ), getauxval(AT_SECURE));

    void *self = dlopen("libdyn.so", RTLD_NOW);
    if (!self) {
        printf("dlopen failed: %s\n", dlerror());
        return 1;
    }
    int (*state)(void) = (int (*)(void))dlsym(self, "lib_state");
    printf("dlsym %d same %d\n", state != NULL, state() > b);
    printf("missing %d\n", dlopen("libnothing.so", RTLD_NOW) == NULL);
    printf("nosym %d\n", dlsym(self, "nothing") == NULL);

    char *big = malloc(1 << 20);
    memset(big, 'x', 1 << 20);
    big = realloc(big, 3 << 20);
    printf("malloc %c%c\n", big[0], big[(1 << 20) - 1]);
    free(big);
    void *page = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    printf("mmap %d protect %d\n", page != MAP_FAILED, mprotect(page, 4096, PROT_READ));
    printf("page %ld sqrt %.6f\n", sysconf(_SC_PAGESIZE), sqrt((double)argc + 1));
    return 0;
}
