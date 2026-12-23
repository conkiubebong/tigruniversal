/* TCP echo with blocking sockets and a thread per connection, then a large full-duplex transfer. */
#include "net.h"

#define CLIENTS 8
#define BIG (2 * 1024 * 1024)

static int lfd, port;
static char replies[CLIENTS][64];

static void *serve(void *arg) {
    int fd = (int)(intptr_t)arg;
    char buf[1500];
    ssize_t n;
    while ((n = recv(fd, buf, sizeof buf, 0)) > 0) send_all(fd, buf, n);
    CHECK(n == 0 && close(fd) == 0);
    return NULL;
}

static void *acceptor(void *arg) {
    int count = (int)(intptr_t)arg;
    pthread_t t[CLIENTS];
    for (int i = 0; i < count; i++) {
        struct sockaddr_in peer;
        socklen_t n = sizeof peer;
        int fd = accept(lfd, (struct sockaddr *)&peer, &n);
        CHECK(fd >= 0 && peer.sin_addr.s_addr == htonl(INADDR_LOOPBACK) && peer.sin_port);
        OK(pthread_create(&t[i], NULL, serve, (void *)(intptr_t)fd));
    }
    for (int i = 0; i < count; i++) OK(pthread_join(t[i], NULL));
    return NULL;
}

static void *client(void *arg) {
    int i = (int)(intptr_t)arg;
    int fd = dial(port);
    struct sockaddr_in peer;
    socklen_t n = sizeof peer;
    CHECK(getpeername(fd, (struct sockaddr *)&peer, &n) == 0 && ntohs(peer.sin_port) == port);
    for (int round = 0; round < 5; round++) {
        char msg[64], back[64] = { 0 };
        int len = snprintf(msg, sizeof msg, "client %d round %d", i, round);
        send_all(fd, msg, len);
        CHECK(recv_all(fd, back, len) == (size_t)len && !memcmp(msg, back, len));
        memcpy(replies[i], back, len + 1);
    }
    CHECK(shutdown(fd, SHUT_WR) == 0);
    char c;
    CHECK(recv(fd, &c, 1, 0) == 0 && close(fd) == 0);
    return NULL;
}

static unsigned char out[BIG], in[BIG];

static void *sender(void *arg) {
    int fd = (int)(intptr_t)arg;
    /* One blocking send must take the whole buffer, however often it has to wait. */
    CHECK(send(fd, out, BIG, 0) == BIG);
    CHECK(shutdown(fd, SHUT_WR) == 0);
    return NULL;
}

int main(void) {
    pthread_t server, t[CLIENTS];
    lfd = listener(&port);
    OK(pthread_create(&server, NULL, acceptor, (void *)(intptr_t)CLIENTS));
    for (int i = 0; i < CLIENTS; i++) OK(pthread_create(&t[i], NULL, client, (void *)(intptr_t)i));
    for (int i = 0; i < CLIENTS; i++) OK(pthread_join(t[i], NULL));
    OK(pthread_join(server, NULL));
    for (int i = 0; i < CLIENTS; i++) printf("%s\n", replies[i]);

    for (int i = 0; i < BIG; i++) out[i] = (unsigned char)(i * 7 + (i >> 11));
    OK(pthread_create(&server, NULL, acceptor, (void *)1));
    int fd = dial(port);
    OK(pthread_create(&t[0], NULL, sender, (void *)(intptr_t)fd));
    msleep(50);   /* let the buffers fill so the sender blocks */
    CHECK(recv(fd, in, BIG, MSG_WAITALL) == BIG);
    char c;
    CHECK(recv(fd, &c, 1, 0) == 0);
    OK(pthread_join(t[0], NULL));
    OK(pthread_join(server, NULL));
    CHECK(!memcmp(in, out, BIG));
    printf("echoed %d bytes\n", BIG);
    close(fd);
    close(lfd);
    return 0;
}
