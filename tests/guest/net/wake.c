/* Scheduler/socket seam: threads blocked in accept, epoll_wait and recv while others compute,
 * sleep or are all blocked; signals interrupting a blocked socket call. */
#include "net.h"

static int port, lfd, ep, stop_fd;
static atomic_int progress;

static void *epoll_server(void *arg) {
    long served = 0;
    for (;;) {
        struct epoll_event e;
        CHECK(epoll_wait(ep, &e, 1, -1) == 1);
        if (e.data.fd == stop_fd) return (void *)served;
        if (e.data.fd == lfd) {
            struct epoll_event add = { .events = EPOLLIN, .data.fd = accept(lfd, NULL, NULL) };
            CHECK(add.data.fd >= 0 && epoll_ctl(ep, EPOLL_CTL_ADD, add.data.fd, &add) == 0);
        } else {
            char buf[64];
            ssize_t n = recv(e.data.fd, buf, sizeof buf, 0);
            CHECK(n >= 0);
            if (!n) close(e.data.fd);
            else { send_all(e.data.fd, buf, n); served += n; }
        }
    }
}

static void *compute(void *arg) {
    while (atomic_load(&progress) >= 0) atomic_fetch_add(&progress, 1);
    return arg;
}

static void *late_client(void *arg) {
    msleep(60);
    int fd = dial(port);
    msleep(60);
    send_all(fd, "late", 4);
    char buf[8] = { 0 };
    CHECK(recv_all(fd, buf, 4) == 4 && !memcmp(buf, "late", 4));
    close(fd);
    return arg;
}

static void on_usr1(int s) { (void)s; }
static atomic_int interrupted;
static void *blocked_recv(void *arg) {
    char c;
    CHECK(recv((int)(intptr_t)arg, &c, 1, 0) == -1 && errno == EINTR);
    atomic_store(&interrupted, 1);
    return NULL;
}

int main(void) {
    pthread_t server, spin, client;
    void *served;
    lfd = listener(&port);
    ep = epoll_create1(0);
    stop_fd = eventfd(0, 0);
    struct epoll_event e = { .events = EPOLLIN, .data.fd = lfd };
    CHECK(ep >= 0 && stop_fd >= 0 && epoll_ctl(ep, EPOLL_CTL_ADD, lfd, &e) == 0);
    e.data.fd = stop_fd;
    CHECK(epoll_ctl(ep, EPOLL_CTL_ADD, stop_fd, &e) == 0);
    OK(pthread_create(&server, NULL, epoll_server, NULL));

    /* Every thread blocked: only the timers of late_client can move things on. */
    OK(pthread_create(&client, NULL, late_client, NULL));
    OK(pthread_join(client, NULL));
    printf("idle wake ok\n");

    /* A thread that never blocks must not starve socket waiters. */
    OK(pthread_create(&spin, NULL, compute, NULL));
    for (int i = 0; i < 20; i++) {
        int fd = dial(port);
        char buf[8] = { 0 };
        send_all(fd, "busy", 4);
        CHECK(recv_all(fd, buf, 4) == 4);
        close(fd);
    }
    CHECK(atomic_load(&progress) >= 0);
    atomic_store(&progress, INT32_MIN);
    OK(pthread_join(spin, NULL));
    printf("served alongside a busy thread\n");

    CHECK(eventfd_write(stop_fd, 1) == 0);
    OK(pthread_join(server, &served));
    printf("bytes served %ld\n", (long)served);

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_usr1;
    CHECK(sigaction(SIGUSR1, &sa, NULL) == 0);
    int s[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, s) == 0);
    int cl = dial(port), sv = accept(lfd, NULL, NULL);
    CHECK(sv >= 0);
    int targets[2] = { sv, s[0] };
    for (int i = 0; i < 2; i++) {
        atomic_store(&interrupted, 0);
        OK(pthread_create(&client, NULL, blocked_recv, (void *)(intptr_t)targets[i]));
        while (!atomic_load(&interrupted)) {
            msleep(20);
            if (!atomic_load(&interrupted)) pthread_kill(client, SIGUSR1);
        }
        OK(pthread_join(client, NULL));
    }
    printf("blocked recv interrupted\n");
    close(cl);
    close(sv);
    close(lfd);
    return 0;
}
