/* File system calls and their errno values. argv[1] is an empty writable directory; the output does
 * not depend on where it is except through getcwd, so both runs use the same path. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

/* Result of a call: its value, or -errno. */
static long r(long v) { return v < 0 ? -errno : v; }
#define T(expr) printf("%-4d %ld\n", __LINE__, r((long)(expr)))
#define OK(expr) printf("%-4d %d\n", __LINE__, (int)(expr))

static void show(const char *path) {
    struct stat st;
    if (stat(path, &st) < 0) {
        printf("stat %s: %d\n", path, -errno);
        return;
    }
    printf("stat %s: mode %o size %lld nlink %d uid %d blk %d\n", path, st.st_mode,
           S_ISDIR(st.st_mode) ? 0LL : (long long)st.st_size, S_ISDIR(st.st_mode) ? 0 : (int)st.st_nlink,
           st.st_uid, st.st_blksize >= 512);
}

static int cmp(const void *a, const void *b) { return strcmp(a, b); }

static void list(const char *path) {
    static char names[1024][300];
    DIR *d = opendir(path);
    if (!d) {
        printf("opendir %s: %d\n", path, -errno);
        return;
    }
    int n = 0;
    struct dirent *e;
    while (n < 1024 && (e = readdir(d))) snprintf(names[n++], 300, "%s %d", e->d_name, e->d_type);
    rewinddir(d);
    int again = 0;
    while (readdir(d)) again++;
    closedir(d);
    qsort(names, n, 300, cmp);
    printf("list %s: %d %d\n", path, n, again);
    for (int i = 0; i < n && n < 40; i++) printf("  %s\n", names[i]);
}

static void content(const char *path) {
    char buf[256];
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        printf("content %s: %d\n", path, -errno);
        return;
    }
    ssize_t n = read(fd, buf, sizeof buf - 1);
    buf[n > 0 ? n : 0] = 0;
    printf("content %s: %zd [%s]\n", path, n, buf);
    close(fd);
}

int main(int argc, char **argv) {
    char buf[8192], cwd[PATH_MAX];
    struct stat st, st2;
    setvbuf(stdout, 0, _IOLBF, 0);
    if (argc < 2) return 2;
    T(chdir(argv[1]));
    OK(getcwd(cwd, sizeof cwd) && strcmp(cwd, argv[1]) == 0);
    T(getcwd(cwd, 2) ? 0 : -1);

    /* create, read, write, seek */
    int fd = open("a.txt", O_RDWR | O_CREAT | O_EXCL, 0644);
    T(fd);
    T(write(fd, "hello world\n", 12));
    T(lseek(fd, 0, SEEK_CUR));
    T(lseek(fd, 6, SEEK_SET));
    T(read(fd, buf, 5));
    OK(memcmp(buf, "world", 5) == 0);
    T(lseek(fd, -3, SEEK_END));
    T(read(fd, buf, 100));
    T(read(fd, buf, 100));
    T(lseek(fd, -100, SEEK_SET));
    T(lseek(fd, 0, 9));
    T(pread(fd, buf, 5, 0));
    OK(memcmp(buf, "hello", 5) == 0);
    T(pread(fd, buf, 5, -1));
    T(pread(fd, buf, 5, 1000));
    T(pwrite(fd, "HE", 2, 0));
    T(lseek(fd, 0, SEEK_CUR));
    T(lseek(fd, 20, SEEK_SET));
    T(write(fd, "!", 1));
    T(fstat(fd, &st));
    printf("size %lld mode %o\n", (long long)st.st_size, st.st_mode);
    T(pread(fd, buf, 9, 12));
    OK(buf[0] == 0 && buf[7] == 0 && buf[8] == '!');
    T(ftruncate(fd, 5));
    content("a.txt");
    T(fsync(fd));
    T(fdatasync(fd));
    T(lseek(fd, 0, SEEK_SET));
    T(write(fd, (void *)16, 4));
    T(read(fd, (void *)16, 4));
    OK(stat("a.txt", &st2) == 0 && st2.st_ino == st.st_ino && st2.st_dev == st.st_dev);
    T(close(fd));
    T(close(fd));
    T(read(fd, buf, 1));

    /* access modes and flags */
    fd = open("a.txt", O_RDONLY);
    T(write(fd, "x", 1));
    T(ftruncate(fd, 0));
    T(fcntl(fd, F_GETFL) & 3);
    close(fd);
    fd = open("a.txt", O_WRONLY | O_APPEND);
    T(read(fd, buf, 1));
    T(write(fd, "+app", 4));
    T(lseek(fd, 0, SEEK_SET));
    T(write(fd, "end", 3));
    T(lseek(fd, 0, SEEK_CUR));
    OK((fcntl(fd, F_GETFL) & O_APPEND) != 0);
    T(fcntl(fd, F_SETFL, 0));
    T(lseek(fd, 0, SEEK_SET));
    T(write(fd, "J", 1));
    close(fd);
    content("a.txt");
    T(open("a.txt", O_RDWR | O_CREAT | O_EXCL, 0644));
    fd = open("a.txt", O_WRONLY | O_TRUNC);
    T(fd);
    close(fd);
    show("a.txt");
    fd = creat("b.txt", 0644);
    T(write(fd, "bee", 3));
    close(fd);

    /* errno */
    T(open("missing", O_RDONLY));
    T(open("", O_RDONLY));
    T(open("missing/x", O_WRONLY | O_CREAT, 0644));
    T(open("a.txt/x", O_RDONLY));
    T(open("a.txt/", O_RDONLY));
    T(open("a.txt/.", O_RDONLY));
    T(open("new/", O_WRONLY | O_CREAT, 0644));
    T(open("a.txt", O_RDONLY | O_DIRECTORY));
    T(open(".", O_WRONLY));
    T(open(".", O_RDONLY | O_CREAT, 0644));
    T(open((char *)8, O_RDONLY));
    char longname[300];
    memset(longname, 'n', 299);
    longname[299] = 0;
    T(open(longname, O_RDONLY));
    T(mkdir(longname, 0755));
    T(stat("B.TXT", &st));

    /* directories */
    T(mkdir("sub", 0755));
    T(mkdir("sub", 0755));
    T(mkdir("sub/deep/", 0755));
    T(mkdir("no/dir", 0755));
    T(mkdir("a.txt", 0755));
    T(mkdir("a.txt/d", 0755));
    T(mkdir(".", 0755));
    show("sub");
    fd = open("sub/deep/f", O_WRONLY | O_CREAT, 0644);
    T(write(fd, "deep", 4));
    close(fd);
    content("sub/../sub/./deep//f");
    content("sub/deep/../../a.txt");
    content("missing/../a.txt");
    content("a.txt/../a.txt");
    list(".");
    list("sub");
    list("a.txt");
    T(rmdir("sub"));
    T(rmdir("a.txt"));
    T(rmdir("sub/."));
    T(rmdir("missing"));
    T(unlink("sub"));
    T(unlink("missing"));
    T(unlink("a.txt/"));
    fd = open(".", O_RDONLY);
    T(read(fd, buf, 10));
    T(write(fd, buf, 1));
    close(fd);

    /* openat and friends */
    int dir = open("sub", O_RDONLY | O_DIRECTORY);
    T(dir);
    fd = openat(dir, "at.txt", O_WRONLY | O_CREAT, 0644);
    T(write(fd, "at", 2));
    close(fd);
    content("sub/at.txt");
    T(fstatat(dir, "at.txt", &st, 0));
    T(fstatat(dir, "", &st, AT_EMPTY_PATH));
    OK(S_ISDIR(st.st_mode));
    T(fstatat(77, "x", &st, 0));
    T(openat(77, "x", O_RDONLY));
    fd = open("a.txt", O_RDONLY);
    T(openat(fd, "x", O_RDONLY));
    T(fchdir(fd));
    close(fd);
    T(mkdirat(dir, "made", 0755));
    T(unlinkat(dir, "made", 0));
    T(unlinkat(dir, "made", AT_REMOVEDIR));
    T(renameat(dir, "at.txt", AT_FDCWD, "moved.txt"));
    content("moved.txt");
    T(faccessat(dir, "deep", R_OK, 0));
    T(fchdir(dir));
    content("deep/f");
    T(chdir(".."));
    close(dir);
    T(chdir("a.txt"));
    T(chdir("missing"));
    T(chdir("sub/deep"));
    OK(getcwd(cwd, sizeof cwd) && strcmp(cwd + strlen(argv[1]), "/sub/deep") == 0);
    T(chdir("../.."));
    T(access("a.txt", R_OK | W_OK));
    T(access("a.txt", X_OK));
    T(access("missing", F_OK));
    T(access("sub", X_OK));
    T(readlink("a.txt", buf, sizeof buf));
    T(readlink("missing", buf, sizeof buf));
    char real[PATH_MAX];
    OK(realpath("sub/../sub/deep/f", real) && strcmp(real + strlen(argv[1]), "/sub/deep/f") == 0);

    /* rename */
    T(rename("b.txt", "c.txt"));
    content("c.txt");
    T(rename("b.txt", "d.txt"));
    T(rename("c.txt", "moved.txt"));
    content("moved.txt");
    T(rename("moved.txt", "moved.txt"));
    T(rename("moved.txt", "Moved.txt"));
    content("Moved.txt");
    content("moved.txt");
    T(rename("Moved.txt", "moved.txt"));
    T(rename("moved.txt", "sub"));
    T(rename("sub", "moved.txt"));
    T(rename("sub", "sub/inside"));
    T(rename("sub/deep", "sub"));
    T(mkdir("empty", 0755));
    T(mkdir("full", 0755));
    T(close(creat("full/x", 0644)));
    T(rename("empty", "full"));
    T(rename("full", "empty"));
    T(rename("empty", "renamed"));
    content("renamed/x");
    T(renameat2(AT_FDCWD, "moved.txt", AT_FDCWD, "a.txt", RENAME_NOREPLACE));
    T(rename(".", "x"));

    /* an unlinked file stays usable */
    fd = open("gone", O_RDWR | O_CREAT, 0644);
    T(write(fd, "still", 5));
    T(unlink("gone"));
    T(stat("gone", &st));
    T(pread(fd, buf, 5, 0));
    T(fstat(fd, &st));
    printf("unlinked nlink %d size %lld\n", (int)st.st_nlink, (long long)st.st_size);
    T(close(creat("gone", 0644)));
    show("gone");
    close(fd);

    /* dup shares the offset */
    fd = open("a.txt", O_RDWR | O_TRUNC);
    T(write(fd, "0123456789", 10));
    int copy = dup(fd);
    T(copy);
    T(lseek(copy, 2, SEEK_SET));
    T(read(fd, buf, 3));
    T(lseek(copy, 0, SEEK_CUR));
    T(dup2(fd, 20));
    T(dup2(20, 20));
    T(dup2(77, 20));
    T(dup2(fd, -1));
    T(dup3(fd, fd, 0));
    T(dup3(fd, 21, O_CLOEXEC));
    T(fcntl(21, F_GETFD));
    T(fcntl(20, F_GETFD));
    T(fcntl(20, F_SETFD, FD_CLOEXEC));
    T(fcntl(20, F_GETFD));
    T(fcntl(fd, F_DUPFD, 30));
    T(fcntl(fd, F_DUPFD_CLOEXEC, 30));
    T(fcntl(fd, F_DUPFD, -1));
    T(close(fd));
    T(read(20, buf, 2));
    T(close(copy));
    T(close(20));
    T(close(21));
    T(close(30));
    T(close(31));
    T(dup(fd));
    fd = open("a.txt", O_RDONLY);
    T(fd);
    T(close(fd));

    /* stdio */
    FILE *f = fopen("s.txt", "w+");
    OK(f != 0);
    for (int i = 0; i < 2000; i++) fprintf(f, "line %d\n", i);
    T(ftell(f));
    T(fseek(f, 0, SEEK_SET));
    int sum = 0, v;
    while (fscanf(f, "line %d\n", &v) == 1) sum += v;
    printf("sum %d\n", sum);
    T(fclose(f));
    show("s.txt");
    T(truncate("s.txt", 7));
    content("s.txt");
    T(truncate("sub", 0));
    T(truncate("missing", 0));
    struct iovec iov[2] = {{"vec", 3}, {"tor\n", 4}};
    fd = open("v", O_RDWR | O_CREAT, 0644);
    T(writev(fd, iov, 2));
    T(lseek(fd, 0, SEEK_SET));
    char one[2], two[16];
    struct iovec in[2] = {{one, 2}, {two, 16}};
    T(readv(fd, in, 2));
    OK(memcmp(one, "ve", 2) == 0 && memcmp(two, "ctor\n", 5) == 0);
    close(fd);

    /* file mappings */
    fd = open("map", O_RDWR | O_CREAT | O_TRUNC, 0644);
    for (int i = 0; i < 10000; i++) buf[i % 4096] = (char)(i % 251), i % 4096 == 4095 ? write(fd, buf, 4096) : 0;
    T(write(fd, buf, 10000 % 4096));
    unsigned char *p = mmap(0, 10000, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
    OK(p != MAP_FAILED);
    long total = 0;
    for (int i = 0; i < 12288; i++) total += p[i];
    printf("mapped sum %ld tail %d\n", total, p[10000] + p[12287]);
    p[0] = 99;
    T(pread(fd, buf, 1, 0));
    printf("private %d\n", buf[0]);
    unsigned char *q = mmap(0, 4096, PROT_READ, MAP_SHARED, fd, 4096);
    printf("offset map %d %d\n", q[0], q[4095]);
    T(close(fd));
    printf("after close %d %d\n", p[5000], q[1]);
    T(munmap(p, 10000));
    T(munmap(q, 4096));
    T(mmap(0, 4096, PROT_READ, MAP_PRIVATE, 77, 0) == MAP_FAILED ? -1 : 0);
    fd = open("map", O_WRONLY);
    T(mmap(0, 4096, PROT_READ, MAP_PRIVATE, fd, 0) == MAP_FAILED ? -1 : 0);
    close(fd);
    fd = open("map", O_RDONLY);
    T(mmap(0, 4096, PROT_WRITE, MAP_SHARED, fd, 0) == MAP_FAILED ? -1 : 0);
    T(mmap(0, 4096, PROT_READ, MAP_PRIVATE, fd, 100) == MAP_FAILED ? -1 : 0);
    close(fd);

    /* many entries */
    T(mkdir("many", 0755));
    for (int i = 0; i < 900; i++) {
        snprintf(buf, 64, "many/entry-with-a-rather-long-name-%04d", i);
        close(creat(buf, 0644));
    }
    list("many");
    for (int i = 0; i < 900; i++) {
        snprintf(buf, 64, "many/entry-with-a-rather-long-name-%04d", i);
        unlink(buf);
    }
    T(rmdir("many"));
    list(".");
    return 0;
}
