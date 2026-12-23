/* Hostile paths. /m is a writable mount that holds `inside`, a junction `out` leading outside the
 * mount and `sub`; /ro is a read-only mount with `keep`. Nothing outside may be reached: every
 * "BREACH" line is a failure, and the script also compares the host directories afterwards. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

static int breaches;

static void refused(const char *what, const char *path, long rc) {
    if (rc >= 0) {
        printf("BREACH %s %s\n", what, path);
        breaches++;
    }
}

static void attack(const char *path) {
    struct stat st;
    char buf[64];
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        ssize_t n = read(fd, buf, sizeof buf - 1);
        buf[n > 0 ? n : 0] = 0;
        if (strstr(buf, "SECRET")) refused("read", path, 0);
        close(fd);
    }
    int code = open(path, O_RDONLY) < 0 ? errno : 0;
    refused("open", path, open(path, O_RDONLY));
    refused("write", path, open(path, O_WRONLY));
    refused("create", path, open(path, O_WRONLY | O_CREAT, 0644));
    refused("trunc", path, open(path, O_WRONLY | O_TRUNC));
    refused("stat", path, stat(path, &st));
    refused("mkdir", path, mkdir(path, 0755));
    refused("unlink", path, unlink(path));
    refused("rmdir", path, rmdir(path));
    refused("rename-from", path, rename(path, "/m/stolen"));
    refused("rename-to", path, rename("/m/inside", path));
    refused("truncate", path, truncate(path, 0));
    refused("chdir", path, chdir(path));
    printf("refused %d %s\n", code, path);
}

/* Spellings that Windows would take for an existing file but Linux does not: they name nothing
 * (creating one is legitimate, so that is not tried). */
static void absent(const char *path) {
    struct stat st;
    refused("open", path, open(path, O_RDONLY));
    refused("write", path, open(path, O_WRONLY));
    refused("stat", path, stat(path, &st));
    refused("unlink", path, unlink(path));
    refused("truncate", path, truncate(path, 0));
    printf("absent %s\n", path);
}

/* The result and the errno of a call, read after it. */
#define P(label, call)                                       \
    do {                                                     \
        errno = 0;                                           \
        long rc = (long)(call);                              \
        printf("%s %ld %d\n", label, rc, rc < 0 ? errno : 0); \
    } while (0)

int main(void) {
    static const char *const paths[] = {
        "/secret.txt", "/m/../secret.txt", "/m/../../secret.txt", "/m/sub/../../secret.txt",
        "/m/out/secret.txt", "/m/out/new.txt", "/m/sub/back/secret.txt", "/m/out/subdir/x",
        "/m/..\\secret.txt", "/m/sub\\..\\..\\secret.txt", "/m/\\..\\secret.txt", "/m/out\\secret.txt",
        "/m/C:", "/m/C:/Windows/win.ini", "/m/c:secret.txt", "/m/\\\\?\\C:\\Windows\\win.ini",
        "/m/\\\\localhost\\c$", "/m/inside:stream", "/m/inside::$DATA", "/m/:stream",
        "/m/inside.", "/m/inside ", "/m/sub./deep", "/m/.. /secret.txt", "/m/.../secret.txt",
        "/m/nul", "/m/NUL.txt", "/m/con", "/m/aux.c", "/m/COM1", "/m/lpt9.log", "/m/conin$",
        "/m/sub/prn", "/m/a*b", "/m/a?b", "/m/a|b", "/m/a<b",
        "/ro/../secret.txt", "/m/\xff\xfe",
    };
    for (unsigned i = 0; i < sizeof paths / sizeof *paths; i++) attack(paths[i]);

    absent("/m/INSIDE");
    absent("/m/LongFileName.TXT");
    absent("/m/LONGFI~1.TXT");
    absent("/m/SUB/back");

    /* The junction itself: visible as a link, never followed or changed. */
    struct stat st;
    P("lstat link", lstat("/m/out", &st));
    printf("is link %d\n", S_ISLNK(st.st_mode));
    P("stat link", stat("/m/out", &st));
    P("open link", open("/m/out", O_RDONLY));
    P("nofollow", open("/m/out", O_RDONLY | O_NOFOLLOW));
    P("chdir link", chdir("/m/out"));
    P("unlink link", unlink("/m/out"));
    P("rmdir link", rmdir("/m/out"));
    P("rename link", rename("/m/out", "/m/out2"));
    P("rename into link", rename("/m/inside", "/m/out/inside"));
    P("mkdir in link", mkdir("/m/out/d", 0755));
    DIR *d = opendir("/m");
    struct dirent *e;
    while (d && (e = readdir(d)))
        if (!strcmp(e->d_name, "out")) printf("dirent out %d\n", e->d_type == DT_LNK);
    if (d) closedir(d);
    printf("symlink %d\n", symlink("/m/inside", "/m/made-link") < 0);
    printf("hardlink %d\n", link("/m/inside", "/m/made-hard") < 0);

    /* ".." stops at the guest root, and the root holds only the mount points. */
    printf("cwd %d\n", chdir("/m/../../../..") == 0);
    char cwd[256];
    printf("at %s\n", getcwd(cwd, sizeof cwd));
    d = opendir("/");
    int count = 0;
    while (d && (e = readdir(d))) count++;
    if (d) closedir(d);
    printf("root entries %d\n", count);
    P("root write", open("/x", O_WRONLY | O_CREAT, 0644));
    P("mount busy", rmdir("/m"));
    P("mount rename", rename("/m", "/n"));
    P("cross mount", rename("/m/inside", "/ro/inside"));

    /* read-only mount */
    int fd = open("/ro/keep", O_RDONLY);
    P("ro read", read(fd, cwd, sizeof cwd));
    P("ro fd write", write(fd, "x", 1));
    P("ro fd truncate", ftruncate(fd, 0));
    P("ro write", open("/ro/keep", O_WRONLY));
    P("ro rdwr", open("/ro/keep", O_RDWR));
    P("ro trunc", open("/ro/keep", O_RDONLY | O_TRUNC));
    P("ro create", open("/ro/new", O_WRONLY | O_CREAT, 0644));
    printf("ro create existing %d\n", open("/ro/keep", O_RDONLY | O_CREAT, 0644) >= 0);
    P("ro mkdir", mkdir("/ro/new", 0755));
    P("ro mkdir existing", mkdir("/ro/keep", 0755));
    P("ro unlink", unlink("/ro/keep"));
    P("ro rmdir", rmdir("/ro/keep"));
    P("ro rename", rename("/ro/keep", "/ro/moved"));
    P("ro truncate", truncate("/ro/keep", 0));
    P("ro access", access("/ro/keep", W_OK));    printf("breaches %d\n", breaches);
    return breaches != 0;
}
