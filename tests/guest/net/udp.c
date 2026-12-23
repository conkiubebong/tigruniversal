/* UDP over 127.0.0.1: boundaries, addresses, peek, truncation, connected sockets, threads. */
#include "net.h"
#include <sys/uio.h>

static void *server(void *arg) {
    int fd = (int)(intptr_t)arg;
    for (;;) {
        char buf[128];
        struct sockaddr_in from;
        socklen_t len = sizeof from;
        ssize_t n = recvfrom(fd, buf, sizeof buf, 0, (struct sockaddr *)&from, &len);
        CHECK(n >= 0 && len == sizeof from);
        if (!n) return NULL;
        for (ssize_t i = 0; i < n; i++) if (buf[i] >= 'a' && buf[i] <= 'z') buf[i] -= 32;
        CHECK(sendto(fd, buf, n, 0, (struct sockaddr *)&from, len) == n);
    }
}

int main(void) {
    int ap, bp, a = bound(SOCK_DGRAM, &ap), b = bound(SOCK_DGRAM, &bp);
    struct sockaddr_in to_b = loop4(bp), from;
    socklen_t len;
    char buf[2000] = { 0 };

    CHECK(recv(b, buf, sizeof buf, MSG_DONTWAIT) == -1 && errno == EAGAIN);
    const char *msgs[] = { "one", "three", "", "datagram four" };
    for (int i = 0; i < 4; i++)
        CHECK(sendto(a, msgs[i], strlen(msgs[i]), 0, (struct sockaddr *)&to_b, sizeof to_b) == (ssize_t)strlen(msgs[i]));
    for (int i = 0; i < 4; i++) {
        struct pollfd p = { b, POLLIN, 0 };
        CHECK(poll(&p, 1, 2000) == 1 && p.revents == POLLIN);
        len = sizeof from;
        ssize_t n = recvfrom(b, buf, sizeof buf, 0, (struct sockaddr *)&from, &len);
        CHECK(n >= 0 && ntohs(from.sin_port) == ap && from.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
        printf("datagram %zd [%.*s]\n", n, (int)n, buf);
    }

    CHECK(sendto(a, "0123456789", 10, 0, (struct sockaddr *)&to_b, sizeof to_b) == 10);
    CHECK(recv(b, buf, 4, MSG_PEEK) == 4 && !memcmp(buf, "0123", 4));
    ssize_t n = recv(b, buf, 4, MSG_TRUNC);
    printf("truncated read reports %zd\n", n);
    CHECK(recv(b, buf, sizeof buf, MSG_DONTWAIT) == -1 && errno == EAGAIN);   /* rest discarded */

    CHECK(sendto(a, "0123456789", 10, 0, (struct sockaddr *)&to_b, sizeof to_b) == 10);
    char x[3], y[3];
    struct iovec iov[2] = { { x, 3 }, { y, 3 } };
    struct msghdr m = { .msg_name = &from, .msg_namelen = sizeof from, .msg_iov = iov, .msg_iovlen = 2 };
    n = recvmsg(b, &m, 0);
    CHECK(n == 6 && (m.msg_flags & MSG_TRUNC) && !memcmp(x, "012", 3) && !memcmp(y, "345", 3));
    printf("recvmsg truncated ok\n");
    struct msghdr s = { .msg_name = &to_b, .msg_namelen = sizeof to_b, .msg_iov = iov, .msg_iovlen = 2 };
    CHECK(sendmsg(a, &s, 0) == 6);
    CHECK(recv(b, buf, sizeof buf, 0) == 6 && !memcmp(buf, "012345", 6));
    printf("sendmsg ok\n");

    for (int i = 0; i < 1400; i++) buf[i] = (char)i;
    CHECK(sendto(a, buf, 1400, 0, (struct sockaddr *)&to_b, sizeof to_b) == 1400);
    char big[2000];
    CHECK(recv(b, big, sizeof big, 0) == 1400 && !memcmp(big, buf, 1400));

    pthread_t t;
    OK(pthread_create(&t, NULL, server, (void *)(intptr_t)b));
    CHECK(connect(a, (struct sockaddr *)&to_b, sizeof to_b) == 0);
    len = sizeof from;
    CHECK(getpeername(a, (struct sockaddr *)&from, &len) == 0 && ntohs(from.sin_port) == bp);
    for (int i = 0; i < 50; i++) {
        char msg[32], back[32] = { 0 };
        int k = snprintf(msg, sizeof msg, "request %d", i);
        CHECK(send(a, msg, k, 0) == k);
        CHECK(recv(a, back, sizeof back - 1, 0) == k);
        if (i % 10 == 0) printf("%s\n", back);
    }
    CHECK(send(a, "", 0, 0) == 0);
    OK(pthread_join(t, NULL));
    close(b);

    /* Nothing listens on b's port now: a connected sender learns of it from the ICMP reply. */
    CHECK(send(a, "x", 1, 0) == 1);
    struct pollfd p = { a, POLLIN, 0 };
    CHECK(poll(&p, 1, 2000) == 1 && (p.revents & POLLERR));
    CHECK(recv(a, buf, sizeof buf, MSG_DONTWAIT) == -1);
    printf("closed port: %s\n", errno == ECONNREFUSED ? "ECONNREFUSED" : "other");
    close(a);
    return 0;
}
