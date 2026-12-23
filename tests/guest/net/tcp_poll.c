/* Single-threaded echo driven by poll, ppoll, select or pselect (argv[1]). */
#include "net.h"

#define CLIENTS 6
#define ROUNDS 20

static const char *mode;

/* Wait for readability of fds[0..n); ready[i] is set for those readable. */
static int wait_read(const int *fds, int n, int *ready, int ms) {
    int rc;
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    if (!strcmp(mode, "poll") || !strcmp(mode, "ppoll")) {
        struct pollfd p[32];
        for (int i = 0; i < n; i++) p[i] = (struct pollfd){ fds[i], POLLIN, 0 };
        rc = mode[1] == 'o' ? poll(p, n, ms) : ppoll(p, n, &ts, NULL);
        CHECK(rc >= 0);
        for (int i = 0; i < n; i++) ready[i] = fds[i] >= 0 && (p[i].revents & (POLLIN | POLLHUP)) != 0;
    } else {
        fd_set set;
        int max = -1;
        FD_ZERO(&set);
        for (int i = 0; i < n; i++)
            if (fds[i] >= 0) { FD_SET(fds[i], &set); if (fds[i] > max) max = fds[i]; }
        struct timeval tv = { ms / 1000, (ms % 1000) * 1000 };
        rc = mode[0] == 's' ? select(max + 1, &set, NULL, NULL, &tv) : pselect(max + 1, &set, NULL, NULL, &ts, NULL);
        CHECK(rc >= 0);
        for (int i = 0; i < n; i++) ready[i] = fds[i] >= 0 && FD_ISSET(fds[i], &set);
    }
    return rc;
}

int main(int argc, char **argv) {
    CHECK(argc == 2);
    mode = argv[1];
    int port, lfd = listener(&port);
    int fds[1 + CLIENTS], ready[1 + CLIENTS], clients[CLIENTS];
    for (int i = 0; i <= CLIENTS; i++) fds[i] = -1;
    fds[0] = lfd;

    struct timespec begin;
    clock_gettime(CLOCK_MONOTONIC, &begin);
    CHECK(wait_read(fds, 1, ready, 80) == 0 && !ready[0]);
    CHECK(elapsed_ms(&begin) >= 60);
    printf("%s timeout ok\n", mode);

    for (int i = 0; i < CLIENTS; i++) {
        clients[i] = dial(port);
        CHECK(wait_read(fds, 1, ready, 2000) == 1 && ready[0]);
        fds[1 + i] = accept(lfd, NULL, NULL);
        CHECK(fds[1 + i] >= 0);
    }
    long total = 0;
    for (int round = 0; round < ROUNDS; round++) {
        int expect = 0;
        for (int i = 0; i < CLIENTS; i++)
            if ((i + round) % 3 != 0) {
                char msg[32];
                int len = snprintf(msg, sizeof msg, "%d:%d;", i, round);
                send_all(clients[i], msg, len);
                expect |= 1 << i;
            }
        while (expect) {
            CHECK(wait_read(fds, 1 + CLIENTS, ready, 2000) > 0);
            CHECK(!ready[0]);
            for (int i = 0; i < CLIENTS; i++)
                if (ready[1 + i]) {
                    char buf[32], back[32];
                    CHECK(expect & (1 << i));   /* idle connections stay quiet */
                    char msg[32];
                    int len = snprintf(msg, sizeof msg, "%d:%d;", i, round);
                    CHECK(recv_all(fds[1 + i], buf, len) == (size_t)len && !memcmp(buf, msg, len));
                    send_all(fds[1 + i], buf, len);
                    CHECK(recv_all(clients[i], back, len) == (size_t)len && !memcmp(back, msg, len));
                    total += len;
                    expect &= ~(1 << i);
                }
        }
    }
    printf("%s echoed %ld bytes\n", mode, total);

    int closed = 0;
    for (int i = 0; i < CLIENTS; i++) close(clients[i]);
    while (closed < CLIENTS) {
        CHECK(wait_read(fds, 1 + CLIENTS, ready, 2000) > 0);
        for (int i = 1; i <= CLIENTS; i++)
            if (ready[i]) {
                char c;
                CHECK(recv(fds[i], &c, 1, 0) == 0);
                close(fds[i]);
                fds[i] = -1;
                closed++;
            }
    }
    printf("%s closed %d\n", mode, closed);

    if (mode[0] == 'p' && mode[1] != 's') {   /* poll and ppoll: special entries */
        struct pollfd p[2] = { { -1, POLLIN, 77 }, { 900, POLLIN, 0 } };
        CHECK(poll(p, 2, 0) == 1);
        CHECK(p[0].revents == 0 && p[1].revents == POLLNVAL);
        printf("negative and bad descriptors ok\n");
    }
    close(lfd);
    return 0;
}
