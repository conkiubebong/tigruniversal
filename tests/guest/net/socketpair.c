/* AF_UNIX socketpair: stream and datagram, between threads and across fork. */
#include "net.h"

static void *upper(void *arg) {
    int fd = (int)(intptr_t)arg;
    char buf[64];
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) > 0) {
        for (ssize_t i = 0; i < n; i++) if (buf[i] >= 'a' && buf[i] <= 'z') buf[i] -= 32;
        send_all(fd, buf, n);
    }
    CHECK(n == 0 && close(fd) == 0);
    return NULL;
}

int main(void) {
    int s[2], status;
    char buf[64] = { 0 };
    pthread_t t;
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, s) == 0);
    OK(pthread_create(&t, NULL, upper, (void *)(intptr_t)s[1]));
    for (int i = 0; i < 20; i++) {
        send_all(s[0], "ping", 4);
        CHECK(recv_all(s[0], buf, 4) == 4 && !memcmp(buf, "PING", 4));
    }
    CHECK(shutdown(s[0], SHUT_WR) == 0);
    CHECK(read(s[0], buf, 1) == 0);
    OK(pthread_join(t, NULL));
    close(s[0]);
    printf("stream between threads ok\n");

    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, s) == 0);
    CHECK(read(s[0], buf, 1) == -1 && errno == EAGAIN);
    struct pollfd p = { s[0], POLLIN | POLLOUT, 0 };
    CHECK(poll(&p, 1, 0) == 1 && p.revents == POLLOUT);
    static char block[8192];
    long queued = 0, drained = 0;
    ssize_t n;
    while ((n = write(s[0], block, sizeof block)) > 0) queued += n;
    CHECK(n == -1 && errno == EAGAIN && queued > 0);
    while ((n = read(s[1], block, sizeof block)) > 0) drained += n;
    CHECK(n == -1 && errno == EAGAIN && drained == queued);
    printf("nonblocking fill and drain ok\n");
    close(s[1]);
    p.events = POLLIN;
    CHECK(poll(&p, 1, 0) == 1 && (p.revents & POLLHUP) && (p.revents & POLLIN));
    CHECK(read(s[0], buf, 1) == 0);
    CHECK(send(s[0], "x", 1, MSG_NOSIGNAL) == -1 && errno == EPIPE);
    close(s[0]);
    printf("peer close ok\n");

    CHECK(socketpair(AF_UNIX, SOCK_DGRAM, 0, s) == 0);
    CHECK(write(s[0], "first", 5) == 5 && write(s[0], "second", 6) == 6);
    CHECK(read(s[1], buf, sizeof buf) == 5);
    CHECK(read(s[1], buf, sizeof buf) == 6 && !memcmp(buf, "second", 6));
    close(s[0]);
    close(s[1]);
    printf("datagram boundaries ok\n");

    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, s) == 0);
    pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        close(s[0]);
        upper((void *)(intptr_t)s[1]);
        _exit(4);
    }
    close(s[1]);
    send_all(s[0], "across fork", 11);
    memset(buf, 0, sizeof buf);
    CHECK(recv_all(s[0], buf, 11) == 11);
    close(s[0]);
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status));
    printf("%s, child %d\n", buf, WEXITSTATUS(status));
    return 0;
}
