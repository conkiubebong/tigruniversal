/* TCP and UDP over ::1. */
#include "net.h"

static struct sockaddr_in6 loop6(int port) {
    struct sockaddr_in6 a;
    memset(&a, 0, sizeof a);
    a.sin6_family = AF_INET6;
    a.sin6_addr = in6addr_loopback;
    a.sin6_port = htons(port);
    return a;
}

static int bound6(int type, int *port) {
    int fd = socket(AF_INET6, type, 0), one = 1;
    CHECK(fd >= 0);
    CHECK(setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &one, sizeof one) == 0);
    struct sockaddr_in6 a = loop6(0);
    CHECK(bind(fd, (struct sockaddr *)&a, sizeof a) == 0);
    socklen_t n = sizeof a;
    CHECK(getsockname(fd, (struct sockaddr *)&a, &n) == 0 && n == sizeof a && a.sin6_family == AF_INET6);
    *port = ntohs(a.sin6_port);
    CHECK(*port);
    return fd;
}

static void *client(void *arg) {
    int port = (int)(intptr_t)arg;
    int fd = socket(AF_INET6, SOCK_STREAM, 0);
    struct sockaddr_in6 a = loop6(port);
    char buf[32] = { 0 };
    CHECK(fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof a) == 0);
    send_all(fd, "over ipv6", 9);
    CHECK(recv_all(fd, buf, 9) == 9);
    printf("tcp %s\n", buf);
    close(fd);
    return NULL;
}

int main(void) {
    int port, fd = bound6(SOCK_STREAM, &port);
    pthread_t t;
    char buf[32] = { 0 }, text[INET6_ADDRSTRLEN];
    struct sockaddr_in6 peer;
    socklen_t n = sizeof peer;
    CHECK(listen(fd, 1) == 0);
    OK(pthread_create(&t, NULL, client, (void *)(intptr_t)port));
    int s = accept(fd, (struct sockaddr *)&peer, &n);
    CHECK(s >= 0 && n == sizeof peer && peer.sin6_family == AF_INET6);
    printf("peer %s\n", inet_ntop(AF_INET6, &peer.sin6_addr, text, sizeof text));
    CHECK(recv_all(s, buf, 9) == 9);
    send_all(s, buf, 9);
    OK(pthread_join(t, NULL));
    close(s);
    close(fd);

    int ap, bp, a = bound6(SOCK_DGRAM, &ap), b = bound6(SOCK_DGRAM, &bp);
    struct sockaddr_in6 to = loop6(bp);
    CHECK(sendto(a, "udp6", 4, 0, (struct sockaddr *)&to, sizeof to) == 4);
    n = sizeof peer;
    memset(buf, 0, sizeof buf);
    CHECK(recvfrom(b, buf, sizeof buf, 0, (struct sockaddr *)&peer, &n) == 4 && ntohs(peer.sin6_port) == ap);
    printf("udp %s from %s\n", buf, inet_ntop(AF_INET6, &peer.sin6_addr, text, sizeof text));
    close(a);
    close(b);
    return 0;
}
