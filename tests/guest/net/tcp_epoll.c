/* Single thread: non-blocking echo server and clients driven by epoll. */
#include "net.h"

#define CLIENTS 12
#define SIZE 100000

struct conn { int fd, client, id, connected, eof; size_t sent, got, head, pending; char buf[8192]; };
static struct conn conns[CLIENTS * 2];
static int nconns, ep;

static char byte_at(int id, size_t i) { return (char)(id * 31 + i * 13 + (i >> 8)); }

static void watch(struct conn *c, uint32_t events, int op) {
    struct epoll_event e = { .events = events, .data.ptr = c };
    CHECK(epoll_ctl(ep, op, c->fd, &e) == 0);
}

static int wait_one(struct epoll_event *e, int ms) {
    int n = epoll_wait(ep, e, 1, ms);
    CHECK(n >= 0);
    return n;
}

static void semantics(void) {
    int port, lfd = listener(&port), one = 1;
    struct epoll_event e = { .events = EPOLLIN, .data.u64 = 0x1122334455667788ull }, got;
    ep = epoll_create1(EPOLL_CLOEXEC);
    CHECK(ep >= 0);
    nonblocking(lfd);
    CHECK(accept(lfd, NULL, NULL) == -1 && errno == EAGAIN);
    CHECK(epoll_ctl(ep, EPOLL_CTL_ADD, lfd, &e) == 0);
    CHECK(epoll_ctl(ep, EPOLL_CTL_ADD, lfd, &e) == -1 && errno == EEXIST);
    struct timespec begin;
    clock_gettime(CLOCK_MONOTONIC, &begin);
    CHECK(wait_one(&got, 80) == 0);
    CHECK(elapsed_ms(&begin) >= 60);
    int c = dial(port);
    CHECK(wait_one(&got, -1) == 1 && got.events == EPOLLIN && got.data.u64 == 0x1122334455667788ull);
    int s = accept4(lfd, NULL, NULL, SOCK_NONBLOCK);
    CHECK(s >= 0 && (fcntl(s, F_GETFL) & O_NONBLOCK));
    CHECK(setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one) == 0);
    CHECK(epoll_ctl(ep, EPOLL_CTL_DEL, lfd, NULL) == 0);
    CHECK(epoll_ctl(ep, EPOLL_CTL_DEL, lfd, NULL) == -1 && errno == ENOENT);
    CHECK(epoll_ctl(ep, EPOLL_CTL_MOD, lfd, &e) == -1 && errno == ENOENT);
    char buf[16];
    CHECK(recv(s, buf, sizeof buf, 0) == -1 && errno == EAGAIN);

    e.events = EPOLLOUT; e.data.fd = s;
    CHECK(epoll_ctl(ep, EPOLL_CTL_ADD, s, &e) == 0);
    CHECK(wait_one(&got, 1000) == 1 && got.events == EPOLLOUT);
    e.events = EPOLLIN;
    CHECK(epoll_ctl(ep, EPOLL_CTL_MOD, s, &e) == 0);
    CHECK(wait_one(&got, 0) == 0);
    CHECK(send(c, "abc", 3, 0) == 3);
    CHECK(wait_one(&got, 1000) == 1 && got.events == EPOLLIN && got.data.fd == s);
    CHECK(wait_one(&got, 1000) == 1);   /* level triggered: reported again */
    printf("level triggered ok\n");

    e.events = EPOLLIN | EPOLLET;
    CHECK(epoll_ctl(ep, EPOLL_CTL_MOD, s, &e) == 0);
    CHECK(wait_one(&got, 1000) == 1);
    CHECK(wait_one(&got, 30) == 0);     /* edge triggered: once until more arrives */
    CHECK(send(c, "d", 1, 0) == 1);
    CHECK(wait_one(&got, 1000) == 1 && (got.events & EPOLLIN));
    CHECK(recv(s, buf, sizeof buf, 0) == 4);
    printf("edge triggered ok\n");

    e.events = EPOLLIN | EPOLLONESHOT;
    CHECK(epoll_ctl(ep, EPOLL_CTL_MOD, s, &e) == 0);
    CHECK(send(c, "e", 1, 0) == 1);
    CHECK(wait_one(&got, 1000) == 1);
    CHECK(wait_one(&got, 30) == 0);
    e.events = EPOLLIN | EPOLLRDHUP;
    CHECK(epoll_ctl(ep, EPOLL_CTL_MOD, s, &e) == 0);
    CHECK(recv(s, buf, sizeof buf, 0) == 1);
    printf("oneshot ok\n");

    CHECK(shutdown(c, SHUT_WR) == 0);
    CHECK(wait_one(&got, 1000) == 1);
    printf("half close events %x\n", got.events & (EPOLLIN | EPOLLRDHUP | EPOLLHUP | EPOLLERR));
    CHECK(recv(s, buf, sizeof buf, 0) == 0);
    CHECK(close(s) == 0);               /* closing removes it from the set */
    CHECK(wait_one(&got, 30) == 0);
    close(c);
    close(lfd);
    close(ep);
}

static void echo_load(void) {
    int port, lfd = listener(&port), done = 0;
    long total = 0;
    ep = epoll_create(8);
    CHECK(ep >= 0);
    nonblocking(lfd);
    struct conn server = { .fd = lfd };
    watch(&server, EPOLLIN, EPOLL_CTL_ADD);
    for (int i = 0; i < CLIENTS; i++) {
        struct conn *c = &conns[nconns++];
        c->client = 1;
        c->id = i;
        c->fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
        CHECK(c->fd >= 0);
        struct sockaddr_in a = loop4(port);
        int rc = connect(c->fd, (struct sockaddr *)&a, sizeof a);
        CHECK(rc == 0 || errno == EINPROGRESS);
        watch(c, EPOLLIN | EPOLLOUT, EPOLL_CTL_ADD);
    }
    while (done < CLIENTS * 2) {
        struct epoll_event ev[5];
        int n = epoll_wait(ep, ev, 5, 5000);
        CHECK(n > 0);
        for (int k = 0; k < n; k++) {
            struct conn *c = ev[k].data.ptr;
            if (c == &server) {
                int fd;
                while ((fd = accept4(lfd, NULL, NULL, SOCK_NONBLOCK)) >= 0) {
                    struct conn *s = &conns[nconns++];
                    s->fd = fd;
                    watch(s, EPOLLIN, EPOLL_CTL_ADD);
                }
                CHECK(errno == EAGAIN);
                continue;
            }
            if (c->fd < 0) continue;
            CHECK(!(ev[k].events & EPOLLERR));
            if (c->client) {
                if (!c->connected && (ev[k].events & EPOLLOUT)) {
                    int err = -1;
                    socklen_t len = sizeof err;
                    CHECK(getsockopt(c->fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0);
                    c->connected = 1;
                }
                if ((ev[k].events & EPOLLOUT) && c->sent < SIZE) {
                    char out[4000];
                    size_t len = SIZE - c->sent < sizeof out ? SIZE - c->sent : sizeof out;
                    for (size_t i = 0; i < len; i++) out[i] = byte_at(c->id, c->sent + i);
                    ssize_t w = send(c->fd, out, len, MSG_NOSIGNAL);
                    if (w < 0) CHECK(errno == EAGAIN);
                    else c->sent += w;
                    if (c->sent == SIZE) watch(c, EPOLLIN, EPOLL_CTL_MOD);
                }
                if (ev[k].events & (EPOLLIN | EPOLLHUP)) {
                    char in[4000];
                    ssize_t r = recv(c->fd, in, sizeof in, 0);
                    if (r < 0) { CHECK(errno == EAGAIN); continue; }
                    CHECK(r > 0);
                    for (ssize_t i = 0; i < r; i++) CHECK(in[i] == byte_at(c->id, c->got + i));
                    c->got += r;
                    total += r;
                    if (c->got == SIZE) { close(c->fd); c->fd = -1; done++; }
                }
            } else {
                if (!c->pending && !c->eof) {
                    ssize_t r = recv(c->fd, c->buf, sizeof c->buf, 0);
                    if (r < 0) CHECK(errno == EAGAIN);
                    else if (r == 0) c->eof = 1;
                    else { c->head = 0; c->pending = r; }
                }
                if (c->pending) {
                    ssize_t w = send(c->fd, c->buf + c->head, c->pending, MSG_NOSIGNAL);
                    if (w < 0) CHECK(errno == EAGAIN);
                    else { c->head += w; c->pending -= w; }
                }
                if (c->eof && !c->pending) { close(c->fd); c->fd = -1; done++; }
                else watch(c, c->pending ? EPOLLOUT : EPOLLIN, EPOLL_CTL_MOD);
            }
        }
    }
    printf("clients %d echoed %ld bytes\n", CLIENTS, total);
    close(lfd);
    close(ep);
}

int main(void) {
    semantics();
    echo_load();
    return 0;
}
