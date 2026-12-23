/* pipe2, the descriptor table around it, and their errno values. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

static long r(long v) { return v < 0 ? -errno : v; }
#define T(expr) printf("%-4d %ld\n", __LINE__, r((long)(expr)))

static volatile int hits;
static void on_pipe(int sig) { hits += sig == SIGPIPE; }

int main(void) {
    static char big[200000];
    char buf[64];
    int p[2];
    struct stat st;
    setvbuf(stdout, 0, _IOLBF, 0);

    T(pipe(p));
    printf("fds %d %d\n", p[0], p[1]);
    T(write(p[1], "through", 7));
    T(read(p[0], buf, 3));
    T(read(p[0], buf + 3, 60));
    printf("%.7s\n", buf);
    T(read(p[1], buf, 1));
    T(write(p[0], "x", 1));
    T(lseek(p[0], 0, SEEK_CUR));
    T(pread(p[0], buf, 1, 0));
    T(fstat(p[0], &st));
    printf("fifo %d size %lld\n", S_ISFIFO(st.st_mode), (long long)st.st_size);
    T(fcntl(p[0], F_GETFL));
    T(fcntl(p[1], F_GETFL));
    T(fcntl(p[0], F_GETPIPE_SZ));
    T(isatty(p[0]));
    struct iovec iov[2] = {{"ab", 2}, {"cd\n", 3}};
    T(writev(p[1], iov, 2));
    T(read(p[0], buf, sizeof buf));
    int extra = dup(p[1]);
    T(close(p[1]));
    T(write(extra, "z", 1));
    T(close(extra));
    T(read(p[0], buf, 10));
    T(read(p[0], buf, 10));
    T(close(p[0]));

    /* no reader */
    signal(SIGPIPE, on_pipe);
    T(pipe(p));
    close(p[0]);
    T(write(p[1], "x", 1));
    printf("sigpipe %d\n", hits);
    signal(SIGPIPE, SIG_IGN);
    T(write(p[1], "x", 1));
    printf("sigpipe %d\n", hits);
    close(p[1]);

    /* non-blocking */
    T(pipe2(p, O_NONBLOCK | O_CLOEXEC));
    T(fcntl(p[0], F_GETFD));
    T(fcntl(p[0], F_GETFL));
    T(read(p[0], buf, 1));
    long total = 0;
    ssize_t n;
    while ((n = write(p[1], big, 4096)) > 0) total += n;
    printf("filled %ld errno %d\n", total, errno);
    T(write(p[1], big, 1));
    T(read(p[0], big, 8192));
    T(write(p[1], big, sizeof big));
    T(read(p[0], big, sizeof big));
    T(fcntl(p[0], F_SETFL, 0));
    T(fcntl(p[0], F_GETFL));
    close(p[0]);
    close(p[1]);
    T(pipe2(p, 12345));
    T(pipe((int *)16));

    /* data survives the ring wrapping */
    T(pipe(p));
    long check = 0;
    for (int round = 0; round < 200; round++) {
        for (int i = 0; i < 1000; i++) big[i] = (char)(round + i);
        if (write(p[1], big, 1000) != 1000 || read(p[0], big + 1000, 1000) != 1000) return 1;
        check += memcmp(big, big + 1000, 1000) == 0;
    }
    printf("rounds %ld\n", check);
    close(p[0]);
    close(p[1]);

    /* standard output redirected through a pipe */
    fflush(stdout);
    int saved = dup(1);
    T(pipe(p));
    dup2(p[1], 1);
    printf("captured %d\n", 42);
    fflush(stdout);
    dup2(saved, 1);
    n = read(p[0], buf, sizeof buf - 1);
    buf[n] = 0;
    printf("got %zd: %s", n, buf);
    T(close(saved));
    T(write(1, "direct\n", 7));
    T(fstat(1, &st));
    return 0;
}
