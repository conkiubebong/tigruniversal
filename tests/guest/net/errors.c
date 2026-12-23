/* Socket errors, options and descriptor behaviour, with Linux values. */
#include "net.h"
#include <sys/ioctl.h>

static const char *name(int e) {
    switch (e) {
    case EBADF: return "EBADF"; case ENOTSOCK: return "ENOTSOCK"; case ENOTCONN: return "ENOTCONN";
    case EADDRINUSE: return "EADDRINUSE"; case EINVAL: return "EINVAL"; case EPIPE: return "EPIPE";
    case EAGAIN: return "EAGAIN"; case EISCONN: return "EISCONN"; case EAFNOSUPPORT: return "EAFNOSUPPORT";
    case ECONNRESET: return "ECONNRESET"; default: return strerror(e);
    }
}
static void report(const char *what, long rc) {
    if (rc >= 0) printf("%s: %ld\n", what, rc);
    else printf("%s: %s\n", what, name(errno));
}

static volatile sig_atomic_t pipes;
static void on_pipe(int s) { (void)s; pipes++; }

static int intopt(int fd, int opt) {
    int v = -1;
    socklen_t n = sizeof v;
    CHECK(getsockopt(fd, SOL_SOCKET, opt, &v, &n) == 0 && n == sizeof v);
    return v;
}

int main(void) {
    char c = 0;
    int p[2], port, one = 1;
    CHECK(pipe(p) == 0);
    report("send on closed fd", send(555, &c, 1, 0));
    report("send on pipe", send(p[1], &c, 1, 0));
    report("bad family", socket(12345, SOCK_STREAM, 0));
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(fd >= 0);
    report("type is stream", intopt(fd, SO_TYPE) == SOCK_STREAM);
    report("listening before", intopt(fd, SO_ACCEPTCONN));
    report("recv unconnected", recv(fd, &c, 1, MSG_DONTWAIT));
    report("accept not listening", accept(fd, NULL, NULL));
    report("reuseaddr", setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one));
    report("keepalive", setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof one));
    report("keepalive set", intopt(fd, SO_KEEPALIVE) != 0);
    close(fd);

    int lfd = listener(&port);
    report("listening after", intopt(lfd, SO_ACCEPTCONN));
    struct sockaddr_in a = loop4(port);
    int other = socket(AF_INET, SOCK_STREAM, 0);
    report("bind in use", bind(other, (struct sockaddr *)&a, sizeof a));
    report("getpeername unconnected", getpeername(other, (struct sockaddr *)&a, &(socklen_t){ sizeof a }));
    close(other);

    a = loop4(port);
    int cl = dial(port), sv = accept(lfd, NULL, NULL);
    CHECK(sv >= 0);
    report("connect twice", connect(cl, (struct sockaddr *)&a, sizeof a));

    int count = -1;
    CHECK(send(cl, "12345", 5, 0) == 5);
    struct pollfd pf = { sv, POLLIN, 0 };
    CHECK(poll(&pf, 1, 2000) == 1);
    msleep(20);
    CHECK(ioctl(sv, FIONREAD, &count) == 0);
    report("FIONREAD", count);
    char buf[8];
    report("read(2) on socket", read(sv, buf, sizeof buf));
    report("write(2) on socket", write(sv, buf, 5));
    report("readback", read(cl, buf, sizeof buf));

    int dup_cl = dup(cl);
    CHECK(dup_cl >= 0 && close(cl) == 0);
    pf = (struct pollfd){ sv, POLLIN, 0 };
    report("peer still open through dup", poll(&pf, 1, 30));
    CHECK(send(dup_cl, "d", 1, 0) == 1);
    report("via dup", recv(sv, &c, 1, 0));

    struct timeval tv = { 0, 60000 };
    CHECK(setsockopt(sv, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv) == 0);
    struct timespec begin;
    clock_gettime(CLOCK_MONOTONIC, &begin);
    report("SO_RCVTIMEO", recv(sv, &c, 1, 0));
    CHECK(elapsed_ms(&begin) >= 40);

    close(dup_cl);
    report("eof", recv(sv, &c, 1, 0));
    report("eof again", recv(sv, &c, 1, 0));
    signal(SIGPIPE, on_pipe);
    send(sv, "x", 1, MSG_NOSIGNAL);   /* draws the reset */
    msleep(50);
    report("send after peer closed", send(sv, "x", 1, MSG_NOSIGNAL));
    report("signals with MSG_NOSIGNAL", pipes);
    report("write after peer closed", write(sv, "x", 1));
    report("signals from write", pipes);
    close(sv);
    close(lfd);

    /* Data then abortive close (linger 0): the peer sees a reset. */
    lfd = listener(&port);
    cl = dial(port);
    sv = accept(lfd, NULL, NULL);
    struct linger lg = { 1, 0 };
    CHECK(sv >= 0 && setsockopt(cl, SOL_SOCKET, SO_LINGER, &lg, sizeof lg) == 0);
    close(cl);
    msleep(50);
    report("recv after reset", recv(sv, &c, 1, 0));
    close(sv);
    close(lfd);
    return 0;
}
