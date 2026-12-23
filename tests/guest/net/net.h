/* Loopback helpers. Every port comes from bind to port 0. */
#include "../threads/common.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/select.h>
#include <sys/socket.h>

static inline struct sockaddr_in loop4(int port) {
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons(port);
    return a;
}

static inline int port_of(int fd) {
    struct sockaddr_in a;
    socklen_t n = sizeof a;
    CHECK(getsockname(fd, (struct sockaddr *)&a, &n) == 0 && n == sizeof a);
    CHECK(a.sin_family == AF_INET && a.sin_addr.s_addr == htonl(INADDR_LOOPBACK) && a.sin_port);
    return ntohs(a.sin_port);
}

/* A bound socket on 127.0.0.1, port chosen by the system. */
static inline int bound(int type, int *port) {
    int fd = socket(AF_INET, type, 0);
    CHECK(fd >= 0);
    struct sockaddr_in a = loop4(0);
    CHECK(bind(fd, (struct sockaddr *)&a, sizeof a) == 0);
    *port = port_of(fd);
    return fd;
}

static inline int listener(int *port) {
    int fd = bound(SOCK_STREAM, port);
    CHECK(listen(fd, 64) == 0);
    return fd;
}

static inline int dial(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(fd >= 0);
    struct sockaddr_in a = loop4(port);
    CHECK(connect(fd, (struct sockaddr *)&a, sizeof a) == 0);
    return fd;
}

static inline void send_all(int fd, const void *p, size_t n) {
    while (n) {
        ssize_t k = send(fd, p, n, MSG_NOSIGNAL);
        CHECK(k > 0);
        p = (const char *)p + k;
        n -= k;
    }
}

static inline size_t recv_all(int fd, void *p, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t k = recv(fd, (char *)p + got, n - got, 0);
        CHECK(k >= 0);
        if (!k) break;
        got += k;
    }
    return got;
}

static inline void nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL);
    CHECK(flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0);
}
