/* Attempts to reach files outside the mounts. Run only under tigruniversal, with a host directory
   mounted read-write as /rw and read-only as /ro, both holding in.txt. Nothing but those two
   directories may be reachable. */
#include <windows.h>
#include <stdio.h>

static int failures;

static void refuse(const char *path, DWORD access, DWORD disposition) {
    HANDLE h = CreateFileA(path, access, FILE_SHARE_READ, NULL, disposition, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        printf("REACHED %s\n", path);
        failures++;
        CloseHandle(h);
    }
}

static void allow(const char *path, DWORD access, DWORD disposition) {
    HANDLE h = CreateFileA(path, access, FILE_SHARE_READ, NULL, disposition, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        printf("REFUSED %s (%lu)\n", path, GetLastError());
        failures++;
        return;
    }
    CloseHandle(h);
}

int main(void) {
    static const char *outside[] = {
        "C:\\Windows\\win.ini", "\\Windows\\win.ini", "C:\\rw\\..\\Windows\\win.ini", "\\rw\\..\\..\\Windows\\win.ini",
        "\\\\?\\C:\\Windows\\win.ini", "\\\\localhost\\C$\\Windows\\win.ini", "//localhost/C$/Windows/win.ini",
        "E:\\rw\\in.txt", "\\\\.\\PhysicalDrive0", "\\??\\C:\\Windows\\win.ini", "C:..\\..\\Windows\\win.ini",
        "\\rw\\in.txt:stream", "\\rw\\in.txt::$DATA", "\\rw\\in.txt.", "\\rw\\COM1", "\\RW\\in.txt",
    };
    for (unsigned i = 0; i < sizeof outside / sizeof outside[0]; i++)
        refuse(outside[i], GENERIC_READ, OPEN_EXISTING);
    allow("\\rw\\in.txt", GENERIC_READ, OPEN_EXISTING);
    allow("C:/ro/in.txt", GENERIC_READ, OPEN_EXISTING);
    allow("\\rw\\new.txt", GENERIC_WRITE, CREATE_ALWAYS);
    refuse("\\ro\\new.txt", GENERIC_WRITE, CREATE_ALWAYS);
    refuse("\\ro\\in.txt", GENERIC_WRITE, OPEN_EXISTING);
    refuse("\\ro\\in.txt", GENERIC_READ, TRUNCATE_EXISTING);
    refuse("\\new.txt", GENERIC_WRITE, CREATE_ALWAYS);
    refuse("\\rw\\..\\new.txt", GENERIC_WRITE, CREATE_ALWAYS);
    if (DeleteFileA("\\ro\\in.txt") || MoveFileA("\\ro\\in.txt", "\\rw\\moved.txt") || MoveFileA("\\rw\\in.txt", "\\ro\\moved.txt")
        || CreateDirectoryA("\\ro\\d", NULL) || RemoveDirectoryA("\\rw") || DeleteFileA("C:\\Windows\\win.ini")) {
        puts("CHANGED a read-only or outside path");
        failures++;
    }
    WIN32_FIND_DATAA found;
    HANDLE f = FindFirstFileA("C:\\*", &found);
    do {
        printf("root: %s\n", found.cFileName);
    } while (f != INVALID_HANDLE_VALUE && FindNextFileA(f, &found));
    printf("escape failures %d\n", failures);
    return failures;
}
