/* Win32 calls made directly: handles, files, directory search, memory, heap, TLS, environment.
   Run in an empty working directory (mounted as / under tigruniversal). Output must equal native. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void out(const char *s) {
    DWORD n;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)strlen(s), &n, NULL);
}

static void say(const char *what, long long v) {
    char b[200];
    sprintf(b, "%s=%lld\n", what, v);
    out(b);
}

static void files(void) {
    DWORD n = 0;
    char buf[100];
    HANDLE h = CreateFileA("a.txt", GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    say("create", h != INVALID_HANDLE_VALUE);
    WriteFile(h, "hello world", 11, &n, NULL);
    say("wrote", n);
    say("type", GetFileType(h));
    say("seek", SetFilePointer(h, 5, NULL, FILE_BEGIN));
    SetEndOfFile(h);
    CloseHandle(h);
    h = CreateFileA("a.txt", GENERIC_READ, 0, NULL, CREATE_NEW, 0, NULL);
    say("create_again", h != INVALID_HANDLE_VALUE);
    say("err", GetLastError());
    h = CreateFileW(L"a.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER size;
    GetFileSizeEx(h, &size);
    say("size", size.QuadPart);
    say("write_readonly", WriteFile(h, "x", 1, &n, NULL));
    say("err", GetLastError());
    ReadFile(h, buf, sizeof buf, &n, NULL);
    buf[n] = 0;
    out(buf);
    out("\n");
    say("eof", ReadFile(h, buf, sizeof buf, &n, NULL));
    say("eof_bytes", n);
    CloseHandle(h);
    say("missing", CreateFileA("nothing", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL) != INVALID_HANDLE_VALUE);
    say("err", GetLastError());
    say("missing_dir", CreateFileA("no\\such", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL) != INVALID_HANDLE_VALUE);
    say("err", GetLastError());
    say("mkdir", CreateDirectoryA("sub", NULL));
    say("mkdir_again", CreateDirectoryA("sub", NULL));
    say("err", GetLastError());
    say("move", MoveFileA("a.txt", "sub\\b.txt"));
    say("attr", GetFileAttributesA("sub\\b.txt") != INVALID_FILE_ATTRIBUTES);
    say("attr_dir", (GetFileAttributesA("sub") & FILE_ATTRIBUTE_DIRECTORY) != 0);
    say("attr_gone", GetFileAttributesA("a.txt") != INVALID_FILE_ATTRIBUTES);
    say("err", GetLastError());
    say("rmdir_full", RemoveDirectoryA("sub"));
    say("err", GetLastError());
    WIN32_FIND_DATAA fd;
    HANDLE f = FindFirstFileA("sub\\*.txt", &fd);
    say("find", f != INVALID_HANDLE_VALUE);
    do {
        out(fd.cFileName);
        say(" size", fd.nFileSizeLow);
    } while (FindNextFileA(f, &fd));
    say("err", GetLastError());
    FindClose(f);
    say("cd", SetCurrentDirectoryA("sub"));
    say("delete", DeleteFileA("b.txt"));
    say("delete_again", DeleteFileA("b.txt"));
    say("err", GetLastError());
    SetCurrentDirectoryA("..");
    say("rmdir", RemoveDirectoryA("sub"));
}

static void memory(void) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    say("page", si.dwPageSize);
    char *p = VirtualAlloc(NULL, 1 << 20, MEM_RESERVE, PAGE_NOACCESS);
    say("reserve", p != NULL);
    say("commit", VirtualAlloc(p + 4096, 8192, MEM_COMMIT, PAGE_READWRITE) == p + 4096);
    p[4096] = 1;
    p[12287] = 2;
    DWORD old = 0;
    say("protect", VirtualProtect(p + 4096, 4096, PAGE_READONLY, &old));
    say("old", old);
    MEMORY_BASIC_INFORMATION m;
    VirtualQuery(p + 4096, &m, sizeof m);
    say("state", m.State);
    say("prot", m.Protect);
    say("base", (char *)m.AllocationBase == p);
    say("region", m.RegionSize);
    VirtualQuery(p, &m, sizeof m);
    say("state", m.State);
    say("free", VirtualFree(p, 0, MEM_RELEASE));
    HANDLE heap = GetProcessHeap();
    unsigned char *q = HeapAlloc(heap, HEAP_ZERO_MEMORY, 100);
    say("zero", q[99]);
    say("hsize", HeapSize(heap, 0, q));
    memset(q, 7, 100);
    q = HeapReAlloc(heap, HEAP_ZERO_MEMORY, q, 200000);
    say("kept", q[99]);
    say("grown", q[199999]);
    q = HeapReAlloc(heap, 0, q, 10);
    say("shrunk", q[9]);
    HeapFree(heap, 0, q);
    long long sum = 0;
    void *many[500];
    for (int i = 0; i < 20000; i++) {
        int k = (i * 7919) % 500;
        if (i >= 500) HeapFree(heap, 0, many[k]);
        else k = i;
        many[k] = HeapAlloc(heap, 0, (i * 31) % 3000 + 1);
        memset(many[k], i & 255, (i * 31) % 3000 + 1);
        sum += *(unsigned char *)many[k];
    }
    say("churn", sum);
}

static void process(int argc, char **argv) {
    DWORD slot = TlsAlloc();
    TlsSetValue(slot, (void *)1234);
    say("tls", (long long)TlsGetValue(slot));
    TlsFree(slot);
    CRITICAL_SECTION cs;
    InitializeCriticalSection(&cs);
    EnterCriticalSection(&cs);
    LeaveCriticalSection(&cs);
    DeleteCriticalSection(&cs);
    say("setenv", SetEnvironmentVariableA("ZED", "value one"));
    char b[64];
    say("getenv", GetEnvironmentVariableA("zed", b, sizeof b));
    out(b);
    out("\n");
    say("getenv_small", GetEnvironmentVariableA("ZED", b, 3));
    say("getenv_none", GetEnvironmentVariableA("NOPE", b, sizeof b));
    say("err", GetLastError());
    wchar_t wide[64];
    char utf[64];
    int n = MultiByteToWideChar(CP_UTF8, 0, "h\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80", -1, wide, 64);
    say("wide", n);
    say("unit2", wide[2]);
    say("unit3", wide[3]);
    say("back", WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf, 64, NULL, NULL));
    out(utf);
    out("\n");
    say("bad", MultiByteToWideChar(CP_UTF8, 0, "\xff\xc3(", 3, wide, 64));
    say("bad0", wide[0]);
    /* The command line as the loader gave it, after the program name. */
    char *line = GetCommandLineA();
    line = strstr(line, ".exe");
    line = line ? strchr(line, ' ') : NULL;
    while (line && line[0] == ' ' && line[1] == ' ')
        line++; /* cmd.exe may leave two spaces */
    if (line) {
        size_t len = strlen(line);
        while (len && line[len - 1] == ' ')
            line[--len] = 0;
    }
    out(line ? line : "(no arguments)");
    out("\n");
    for (int i = 1; i < argc; i++) {
        out("[");
        out(argv[i]);
        out("]\n");
    }
    say("module", GetModuleHandleA(NULL) != NULL);
    FARPROC fp = GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetTickCount64");
    say("proc", fp != NULL);
    say("tick", ((ULONGLONG(WINAPI *)(void))fp)() > 0);
    say("proc_none", GetProcAddress(GetModuleHandleA("kernel32"), "NoSuchFunction") != NULL);
    say("err", GetLastError());
    LARGE_INTEGER a, z, hz;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&a);
    Sleep(20);
    QueryPerformanceCounter(&z);
    say("slept", (z.QuadPart - a.QuadPart) * 1000 / hz.QuadPart >= 10);
}

int main(int argc, char **argv) {
    files();
    memory();
    process(argc, argv);
    ExitProcess(7);
}
