/* Each mode ends the process in a different way; exit code and stdout must equal native. */
#include <windows.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

volatile int zero = 0;

static void on_segv(int sig) {
    fputs("caught SIGSEGV\n", stdout);
    exit(sig);
}

static LONG CALLBACK skip_ud2(EXCEPTION_POINTERS *p) {
    if (p->ExceptionRecord->ExceptionCode == 0xC000001D) {
        fputs("vectored: illegal instruction\n", stdout);
        p->ContextRecord->Rip += 2;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (p->ExceptionRecord->ExceptionCode == 0xE0000001) {
        printf("vectored: code %lx args %lu %llu\n", p->ExceptionRecord->ExceptionCode,
               p->ExceptionRecord->NumberParameters,
               (unsigned long long)p->ExceptionRecord->ExceptionInformation[0]);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (p->ExceptionRecord->ExceptionCode == 0xC0000005) {
        printf("vectored: access kind %llu address %llu\n",
               (unsigned long long)p->ExceptionRecord->ExceptionInformation[0],
               (unsigned long long)p->ExceptionRecord->ExceptionInformation[1]);
        TerminateProcess(GetCurrentProcess(), 9);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void bye(void) { fputs("atexit ran\n", stdout); }

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "";
    atexit(bye);
    printf("mode %s\n", mode);
    fflush(stdout);
    if (!strcmp(mode, "return")) return 42;
    if (!strcmp(mode, "exit")) exit(-1);
    if (!strcmp(mode, "_exit")) { fputs("buffered\n", stdout); _exit(3); }
    if (!strcmp(mode, "exitprocess")) { fputs("buffered\n", stdout); ExitProcess(5); }
    if (!strcmp(mode, "terminate")) { fputs("buffered\n", stdout); TerminateProcess(GetCurrentProcess(), 6); }
    if (!strcmp(mode, "null")) { *(volatile int *)(size_t)zero = 1; }
    if (!strcmp(mode, "divide")) { printf("%d\n", 100 / zero); }
    if (!strcmp(mode, "abort")) abort();
    if (!strcmp(mode, "signal")) { signal(SIGSEGV, on_segv); *(volatile int *)(size_t)zero = 1; }
    if (!strcmp(mode, "raise")) { signal(SIGINT, on_segv); raise(SIGINT); }
    if (!strcmp(mode, "vectored")) {
        setvbuf(stdout, NULL, _IONBF, 0);
        AddVectoredExceptionHandler(1, skip_ud2);
        __asm__ volatile("ud2");
        fputs("resumed\n", stdout);
        ULONG_PTR a = 77;
        RaiseException(0xE0000001, 0, 1, &a);
        fputs("resumed again\n", stdout);
        *(volatile int *)(size_t)(zero + 16) = 1;
    }
    if (!strcmp(mode, "raiseexception")) RaiseException(0xE0000002, 0, 0, NULL);
    if (!strcmp(mode, "doublefree")) { void *p = HeapAlloc(GetProcessHeap(), 0, 8); HeapFree(GetProcessHeap(), 0, p); HeapFree(GetProcessHeap(), 0, p); }
    return 0;
}
